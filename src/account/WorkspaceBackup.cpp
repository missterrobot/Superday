#include "account/WorkspaceBackup.h"
#include "persistence/Database.h"
#include "security/InterviewVault.h"
#include <QCborArray>
#include <QCborMap>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSqlQuery>
#include <QSqlError>
#include <QSqlRecord>
#include <QTemporaryDir>
#include <QtEndian>
#include <algorithm>

namespace ic::WorkspaceBackup {
namespace {
// Explicitly exclude authentication, device configuration, transcripts,
// debrief evidence, model caches, and transient API requests.
const QStringList tables{
    "candidate_profiles", "resume_documents", "candidate_facts", "job_profiles", "interview_materials",
    "applications", "interviews", "interview_preparations", "questions", "question_variants", "prepared_answers",
    "answer_versions", "talking_points", "follow_up_relationships", "anticipated_questions",
    "conversation_sessions", "call_notes", "interview_sessions", "planner_items", "thank_yous", "calendar_links",
    "interview_debriefs"
};
const QStringList preferences{
    "workspace.profileId", "workspace.resumeId", "workspace.jobId", "workspace.preparationId",
    "library.preparationId", "tracker.keyId", "tracker.keyCheck", "tracker.recovery", "tracker.passphraseOnly"
};
QByteArray digest(const QByteArray &bytes)
{
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
}
bool writeFile(const QString &path, const QByteArray &data)
{
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit();
}
// The shared JSON library is device content. Generated and personally saved
// questions may also have tier "library", so filter by preparation instead.
QString bankRows(const QString &table, const QString &schema = {})
{
    const QString profiles = "SELECT id FROM " + schema + "candidate_profiles WHERE name='Question bank'";
    const QString preps = "SELECT id FROM " + schema + "interview_preparations WHERE profile_id IN (" + profiles + ")";
    const QString questions = "SELECT id FROM " + schema + "questions WHERE preparation_id IN (" + preps + ")";
    const QString answers = "SELECT id FROM " + schema + "prepared_answers WHERE question_id IN (" + questions + ")";
    if (table == "candidate_profiles") return "name='Question bank'";
    if (table == "interview_preparations") return "profile_id IN (" + profiles + ")";
    if (table == "questions") return "preparation_id IN (" + preps + ")";
    if (table == "follow_up_relationships")
        return "preparation_id IN (" + preps + ") OR parent_question_id IN (" + questions +
               ") OR child_question_id IN (" + questions + ")";
    if (table == "question_variants" || table == "prepared_answers" || table == "anticipated_questions")
        return "question_id IN (" + questions + ")";
    if (table == "answer_versions" || table == "talking_points") return "answer_id IN (" + answers + ")";
    return {};
}

// Restore local bank records inside the new database transaction. Offset IDs
// because another device can use the same primary keys for personal records.
bool preserveBank(Database &db, Database &local)
{
    const auto prep = local.preference("library.preparationId").toLongLong();
    if (prep <= 0) return true;
    QSqlQuery q(db.sql());
    QMap<QString, qint64> offsets;
    const QMap<QString, QString> links{
        {"profile_id","candidate_profiles"}, {"preparation_id","interview_preparations"},
        {"question_id","questions"}, {"parent_question_id","questions"},
        {"child_question_id","questions"}, {"answer_id","prepared_answers"}
    };
    for (const QString &table : tables) {
        const auto where = bankRows(table, "device.");
        if (where.isEmpty() || table == "anticipated_questions") continue;
        if (!q.exec("SELECT coalesce(max(id),0) FROM main." + table) || !q.next()) return false;
        offsets[table] = q.value(0).toLongLong();
        q.finish();
        QStringList columns;
        const auto record = db.sql().record(table);
        for (int i = 0; i < record.count(); ++i) {
            const QString col = record.fieldName(i);
            const QString ref = col == "id" ? table : links.value(col);
            columns << (ref.isEmpty() ? col : col + "+" + QString::number(offsets.value(ref)));
        }
        if (!q.exec("INSERT INTO main." + table + " SELECT " + columns.join(',') +
                    " FROM device." + table + " WHERE " + where)) return false;
    }
    const auto newId = QString::number(prep + offsets.value("interview_preparations"));
    return q.exec("SELECT 1 FROM main.interview_preparations WHERE id=" + newId) && q.next()
           && db.setPreference("library.preparationId", newId);
}

QCborMap capture(Database &db, QString &error, bool localCopy = false)
{
    error = "Could not read the local workspace.";
    auto sql = db.sql();
    const QString base = QFileInfo(sql.databaseName()).canonicalPath();
    QCborMap data, prefs;
    for (const auto &name : preferences) {
        if (!localCopy && name == "library.preparationId") continue;
        auto value = db.preference(name);
        if (!value.isEmpty())
            prefs.insert(name, value);
    }
    data.insert(QStringLiteral("preferences"), prefs);
    qint64 bytes = 0;
    for (const QString &table : tables) {
        QSqlQuery q(sql);
        q.setForwardOnly(true);
        QString query = "SELECT * FROM " + table;
        const auto bank = localCopy ? QString() : bankRows(table);
        if (table == "interview_debriefs")
            query = "SELECT interview_id, NULL AS draft, approved FROM interview_debriefs WHERE approved IS NOT NULL";
        else if (!bank.isEmpty() && table != "anticipated_questions")
            query += " WHERE NOT (" + bank + ")";
        if (!q.exec(query + " ORDER BY rowid"))
            return {};
        const auto record = q.record();
        QCborArray rows, columns;
        // A migrated database and a fresh database may use different physical
        // column orders. Use the same fingerprint on both devices.
        QList<int> order;
        for (int i = 0; i < record.count(); ++i)
            order.append(i);
        std::sort(order.begin(), order.end(), [&record](int a, int b) {
            return record.fieldName(a) < record.fieldName(b);
        });
        for (int i : order)
            columns.append(record.fieldName(i));
        rows.append(columns);
        while (q.next()) {
            QCborArray row;
            for (int i : order) {
                const auto v = q.value(i);
                if (!localCopy && table == "anticipated_questions" && record.fieldName(i) == "question_id"
                    && !q.isNull(i)) {
                    QSqlQuery linked(sql);
                    if (!linked.exec("SELECT 1 FROM questions WHERE id=" + QString::number(v.toLongLong())
                                     + " AND " + bankRows("questions"))) return {};
                    if (linked.next()) { row.append(QCborValue(nullptr)); continue; }
                }
                if (table == "resume_documents" && record.fieldName(i) == "stored_path") {
                    QByteArray fileBytes;
                    if (!v.toString().isEmpty()) {
                        const auto path = QFileInfo(v.toString()).canonicalFilePath();
                        QFile f(path);
                        if ((!path.startsWith(base + "/resumes/") && !path.startsWith(base + "/examples/"))
                            || !f.open(QIODevice::ReadOnly) || f.size() <= 0 || f.size() > maxBytes - bytes
                            || (fileBytes = f.readAll()).size() != f.size()) {
                            error = "A saved resume is missing, outside the workspace or too large. Check your resume files.";
                            return {};
                        }
                    }
                    row.append(fileBytes.isEmpty() ? QByteArray("") : fileBytes);
                    bytes += fileBytes.size();
                } else {
                    if (q.isNull(i))
                        row.append(QCborValue(nullptr));
                    else if (v.metaType().id() == QMetaType::QString && v.toString().isEmpty())
                        row.append(QStringLiteral(""));
                    else
                        row.append(QCborValue::fromVariant(v));
                    bytes += v.toByteArray().size() + 8;
                }
            }
            if (bytes > maxBytes) {
                error = "This workspace exceeds the 64 MB backup limit.";
                return {};
            }
            rows.append(row);
        }
        if (q.lastError().isValid())
            return {};
        data.insert(table, rows);
    }
    error.clear();
    return data;
}
bool install(const QCborMap &data, const QString &root, const QString &phrase, QString &error,
             Database *local = nullptr, const QString &syncState = {})
{
    error = "Could not restore this workspace. The current workspace is unchanged.";
    if (data.isEmpty() || root.isEmpty() || !QDir().mkpath(root))
        return false;
    QTemporaryDir dir(root + "/copy-XXXXXXXXXXXX");
    if (!dir.isValid())
        return false;
    Database db(dir.path() + "/interview-copilot.sqlite");
    auto sql = db.sql();
    if (!db.isOpen())
        return false;
    if (local) {
        QSqlQuery attach(sql);
        attach.prepare("ATTACH DATABASE ? AS device");
        attach.addBindValue(local->sql().databaseName());
        if (!attach.exec())
            return false;
    }
    if (!sql.transaction())
        return false;
    const auto prefs = data.value(QStringLiteral("preferences")).toMap();
    error = "Could not restore workspace preferences.";
    for (const auto &name : preferences) {
        if (prefs.contains(name) && !db.setPreference(name, prefs.value(name).toString()))
            return false;
    }
    if (!phrase.isEmpty()) {
        error = "Could not unlock the interview notes in this backup.";
        InterviewVault check(db);
        if (check.initialized() && (!check.recoverable() || !check.usePassphrase(phrase)))
            return false;
    }
    for (const auto &table : tables) {
        error = "Incompatible backup table " + table;
        const auto rows = data.value(table).toArray();
        if (rows.isEmpty())
            return false;
        QStringList cols;
        for (const auto column : rows.at(0).toArray())
            cols.append(column.toString());
        const auto record = sql.record(table);
        if (cols.size() != record.count())
            return false;
        // Upgraded SQLite databases can have ALTERed columns in a different
        // order. Map by name and bind only fields from the local schema.
        QStringList placeholders;
        QList<int> positions;
        for (int i = 0; i < record.count(); ++i) {
            const int position = cols.indexOf(record.fieldName(i));
            if (position < 0)
                return false;
            positions.append(position);
            placeholders << "?";
        }
        QSqlQuery insert(sql);
        if (!insert.prepare("INSERT INTO " + table + " VALUES (" + placeholders.join(',') + ")"))
            return false;
        for (qsizetype index = 1; index < rows.size(); ++index) {
            const auto row = rows.at(index).toArray();
            if (row.size() != cols.size())
                return false;
            for (int i = 0; i < record.count(); ++i) {
                const auto value = row.at(positions.at(i));
                if (table == "resume_documents" && record.fieldName(i) == "stored_path") {
                    if (!value.isByteArray())
                        return false;
                    const auto bytes = value.toByteArray();
                    QString path = QStringLiteral("");
                    if (!bytes.isEmpty()) {
                        const auto ext = QFileInfo(row.at(positions.at(record.indexOf("filename"))).toString()).suffix().toLower();
                        static const QRegularExpression safe("^[a-z0-9]{1,8}$");
                        const auto profileId = row.at(positions.at(record.indexOf("profile_id"))).toInteger();
                        const QString folder = dir.path() + "/resumes/" + QString::number(profileId);
                        path = folder + "/" + QString::number(index) + "-" + QString::fromLatin1(digest(bytes))
                            + "." + (safe.match(ext).hasMatch() ? ext : QStringLiteral("bin"));
                        if (!QDir().mkpath(folder) || !writeFile(path, bytes))
                            return false;
                    }
                    insert.bindValue(i, path);
                } else if (value.isString() && value.toString().isEmpty()) {
                    // Qt can decode an empty CBOR string as a null QString.
                    // Preserve empty SQL text separately from a SQL NULL.
                    insert.bindValue(i, QStringLiteral(""));
                } else if (value.isByteArray() && value.toByteArray().isEmpty()) {
                    insert.bindValue(i, QByteArray(""));
                } else {
                    insert.bindValue(i, value.isNull() ? QVariant() : value.toVariant());
                }
            }
            if (!insert.exec()) {
                error = "Could not restore the saved records in " + table + ".";
                return false;
            }
        }
    }
    if (local) {
        // Older payloads included the sender's bank. Drop it only in the
        // staging database before installing this device's own copy.
        QSqlQuery clean(sql);
        error = "Could not preserve this device's question bank.";
        for (auto it = tables.crbegin(); it != tables.crend(); ++it) {
            const auto where = bankRows(*it);
            if (!where.isEmpty() && *it != "anticipated_questions"
                && !clean.exec("DELETE FROM main." + *it + " WHERE " + where)) return false;
        }
        if (!clean.exec("DELETE FROM main.user_preferences WHERE key='library.preparationId'")
            || !clean.exec("INSERT OR IGNORE INTO main.user_preferences SELECT * FROM device.user_preferences "
                           "WHERE key IN ('library.jsonPaths','library.jsonPath')")
            || !preserveBank(db, *local)) return false;
    }
    if (local && syncState.isEmpty()) {
        // Restoring a manual backup is still the same device. Retain its
        // identity and usage limit, but do not treat a backup as an edit of
        // the latest cloud revision. Divergent data must go to conflict review.
        QSqlQuery carry(sql);
        if (!carry.exec("INSERT OR IGNORE INTO main.user_preferences SELECT * FROM device.user_preferences "
                        "WHERE key IN ('sync.device','sync.traffic','sync.protection','sync.enabled')")
            || !db.setPreference("sync.firstCheck", "done"))
            return false;
    }
    // Device data never enters the cloud payload. Only carry it forward for
    // records with a matching local identity, in the same atomic transaction.
    if (local && !syncState.isEmpty()) {
        error = "Could not preserve local device settings.";
        QSqlQuery carry(sql);
        if (!carry.exec("INSERT OR IGNORE INTO main.user_preferences SELECT * FROM device.user_preferences "
                        "WHERE key NOT LIKE 'tracker.%' AND key != 'sync.state' AND key NOT LIKE 'workspace.%' "
                        "AND key != 'library.preparationId'") || !db.setPreference("sync.state", syncState)
            || !db.setPreference("sync.firstCheck", "done"))
            return false;
        const QString profiles = "SELECT p.id FROM main.candidate_profiles p JOIN device.candidate_profiles l "
                                 "ON p.id=l.id AND p.created_at=l.created_at";
        for (const auto &table : {QString("google_accounts"), QString("calendar_connections")}) {
            if (!carry.exec("INSERT INTO main." + table + " SELECT * FROM device." + table +
                            " WHERE profile_id IN (" + profiles + ")"))
                return false;
        }
        const QString sessions = "SELECT s.id FROM main.conversation_sessions s JOIN device.conversation_sessions l "
                                 "ON s.id=l.id AND s.started_at=l.started_at";
        if (!carry.exec("INSERT INTO main.transcript_segments SELECT * FROM device.transcript_segments "
                        "WHERE session_id IN (" + sessions + ")"))
            return false;
        if (local->preference("tracker.keyId") == db.preference("tracker.keyId")) {
            if (!carry.exec("INSERT INTO main.transcript_runs SELECT * FROM device.transcript_runs WHERE "
                            "session_id IN (SELECT session_id FROM main.interview_sessions) AND session_id IN (" +
                            sessions + ")") ||
                !carry.exec("INSERT INTO main.interview_speech SELECT * FROM device.interview_speech "
                            "WHERE session_id IN (SELECT session_id FROM main.transcript_runs)"))
                return false;
        }
    }
    QSqlQuery check(sql);
    error = "Backup data failed the integrity check.";
    if (!check.exec("INSERT INTO questions_fts(question_id,body) SELECT id,canonical FROM questions")
        || !check.exec("PRAGMA foreign_key_check") || check.next())
        return false;
    check.finish();
    if (!sql.commit())
        return false;
    // Switch a small pointer file atomically. Never overwrite a running database.
    error = "Could not activate the restored workspace.";
    if (!writeFile(root + "/current", QFileInfo(dir.path()).fileName().toUtf8()))
        return false;
    dir.setAutoRemove(false);
    error.clear();
    return true;
}
} // namespace

QString accountRoot(const QString &base, const QString &subject)
{
    return subject.isEmpty() ? base : base + "/accounts/" + QString::fromLatin1(digest(subject.toUtf8()));
}

QString current(const QString &root)
{
    QFile f(root + "/current");
    if (!f.exists())
        return root + "/initial";
    static const QRegularExpression safe("^copy-[a-zA-Z0-9_-]{6,32}$");
    const auto id = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.read(48)) : QString();
    if (!safe.match(id).hasMatch())
        return {};
    const QString dir = root + "/" + id;
    return QFileInfo(dir + "/interview-copilot.sqlite").isFile() ? dir : QString();
}

bool copyLocal(Database &source, const QString &root, QString &error)
{
    auto data = capture(source, error, true);
    return !data.isEmpty() && install(data, root, {}, error);
}

QByteArray fingerprint(Database &db, bool &empty, QString &error)
{
    auto data = capture(db, error);
    if (data.isEmpty())
        return {};
    empty = true;
    for (const auto &table : tables)
        empty &= data.value(table).toArray().size() <= 1;
    // Selection and key wrapping can change independently on each device.
    const auto prefs = data.take(QStringLiteral("preferences")).toMap();
    for (const auto &key : {QString("library.preparationId"), QString("tracker.keyId")})
        if (prefs.contains(key))
            data.insert(key, prefs.value(key));
    return digest(QCborValue(data).toCbor());
}
QByteArray create(Database &db, const InterviewVault &vault, const QString &subject,
                  const QString &phrase, QString &error)
{
    return createSync(db, vault, subject, phrase, {}, error);
}
QByteArray createSync(Database &db, const InterviewVault &vault, const QString &subject,
                      const QString &phrase, const QCborMap &metadata, QString &error, bool accountKey)
{
    auto task = prepareEncryption(db, vault, subject, phrase, metadata, error, accountKey);
    return task ? task(error) : QByteArray{};
}

EncryptionTask prepareEncryption(Database &db, const InterviewVault &vault, const QString &subject,
                                 const QString &phrase, const QCborMap &metadata, QString &error, bool accountKey)
{
    if (phrase.size() < 12 || subject.isEmpty()) {
        error = "Enter a backup passphrase of at least 12 characters.";
        return {};
    }
    if (vault.initialized() && !vault.unlocked()) {
        error = "Unlock interview storage in Privacy before backing up.";
        return {};
    }
    auto data = capture(db, error);
    if (data.isEmpty())
        return {};
    auto recovery = vault.backupRecoveryTask(phrase);
    // Read SQLite only on its owning thread. All password derivation,
    // compression and encryption can now run on an independent snapshot.
    return [data = std::move(data), recovery, phrase, subject, metadata, accountKey](QString &error) mutable -> QByteArray {
        if (recovery) {
            const auto wrapped = recovery();
            if (wrapped.isEmpty()) {
                error = "Could not protect the private notes.";
                return {};
            }
            auto prefs = data.value(QStringLiteral("preferences")).toMap();
            prefs.insert(QStringLiteral("tracker.recovery"), QString::fromLatin1(wrapped.toBase64()));
            prefs.insert(QStringLiteral("tracker.passphraseOnly"), QStringLiteral("1"));
            data.insert(QStringLiteral("preferences"), prefs);
        }
        if (!metadata.isEmpty())
            data.insert(QStringLiteral("sync"), metadata);
        const QByteArray encoded = QCborValue(data).toCbor();
        if (encoded.size() > maxBytes) {
            error = "This workspace exceeds the 64 MB backup limit.";
            return {};
        }
        const auto encrypted = InterviewVault::protectBackup(true, qCompress(encoded), phrase,
                                                             metadata.isEmpty() ? subject : "sync-v1/" + subject, accountKey);
        if (encrypted.isEmpty() || encrypted.size() > maxBytes) {
            error = "Could not encrypt the workspace.";
            return {};
        }
        return encrypted;
    };
}
static QCborMap decode(const QByteArray &backup, const QString &subject, const QString &phrase, QString &error,
                       bool accountKey = false)
{
    error = accountKey ? "Cannot verify this backup for your Google account. No workspace was changed."
                       : "Check your passphrase and account. No workspace was changed.";
    if (backup.size() > maxBytes || subject.isEmpty())
        return {};
    const auto compressed = InterviewVault::protectBackup(false, backup, phrase, subject, accountKey);
    if (compressed.size() <= 4 || qFromBigEndian<quint32>(compressed.constData()) > maxBytes)
        return {};
    QCborParserError parse;
    const auto data = QCborValue::fromCbor(qUncompress(compressed), &parse);
    if (parse.error != QCborError::NoError || !data.isMap())
        return {};
    error.clear();
    return data.toMap();
}
bool restore(const QByteArray &backup, const QString &root, const QString &subject,
             const QString &phrase, QString &error, Database *local, bool accountKey)
{
    const auto data = decode(backup, subject, phrase, error, accountKey);
    return !data.isEmpty() && install(data, root, phrase, error, local);
}
QCborMap openSync(const QByteArray &file, const QString &subject, const QString &phrase, QString &error, bool accountKey)
{
    if (subject.isEmpty())
        return {};
    return decode(file, "sync-v1/" + subject, phrase, error, accountKey);
}
bool applySync(const QCborMap &data, Database &local, const QString &root, const QString &phrase,
               const QString &syncState, QString &error)
{
    return data.contains(QStringLiteral("sync")) && install(data, root, phrase, error, &local, syncState);
}
} // namespace ic::WorkspaceBackup
