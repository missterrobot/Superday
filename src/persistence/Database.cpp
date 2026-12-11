#include "persistence/Database.h"

#include <QHash>
#include <cstring>

#include <QList>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QUuid>
#include <QVariant>

namespace ic {
namespace {

QString nowIso()
{
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
}

qint64 insertedId(QSqlQuery &query, const QSqlDatabase &database)
{
    const qint64 reported = query.lastInsertId().toLongLong();
    if (reported > 0)
        return reported;
    QSqlQuery idQuery(database);
    if (idQuery.exec(QStringLiteral("SELECT last_insert_rowid()")) && idQuery.next())
        return idQuery.value(0).toLongLong();
    return 0;
}

QString textOrEmpty(const QString &value)
{
    return value.isNull() ? QStringLiteral("") : value;
}

const char *kSchema = R"SQL(
CREATE TABLE IF NOT EXISTS schema_migrations (
    version INTEGER PRIMARY KEY,
    applied_at TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS candidate_profiles (
    id INTEGER PRIMARY KEY,
    name TEXT NOT NULL,
    summary TEXT NOT NULL DEFAULT '',
    created_at TEXT NOT NULL,
    updated_at TEXT NOT NULL,
    active_resume_id INTEGER
);
CREATE TABLE IF NOT EXISTS resume_documents (
    id INTEGER PRIMARY KEY,
    profile_id INTEGER NOT NULL,
    filename TEXT NOT NULL,
    format TEXT NOT NULL,
    extracted_text TEXT NOT NULL,
    limitation TEXT NOT NULL DEFAULT '',
    imported_at TEXT NOT NULL,
    stored_path TEXT NOT NULL DEFAULT '',
    version_label TEXT NOT NULL DEFAULT '',
    parse_status TEXT NOT NULL DEFAULT 'extracted',
    checksum TEXT NOT NULL DEFAULT '',
    FOREIGN KEY(profile_id) REFERENCES candidate_profiles(id) ON DELETE CASCADE
);
CREATE TABLE IF NOT EXISTS candidate_facts (
    id INTEGER PRIMARY KEY,
    profile_id INTEGER NOT NULL,
    category TEXT NOT NULL,
    content TEXT NOT NULL,
    source_document_id INTEGER,
    source_passage TEXT NOT NULL DEFAULT '',
    confidence REAL NOT NULL,
    verification_status TEXT NOT NULL,
    updated_at TEXT NOT NULL,
    origin TEXT NOT NULL DEFAULT 'resume',
    FOREIGN KEY(profile_id) REFERENCES candidate_profiles(id) ON DELETE CASCADE
);
CREATE TABLE IF NOT EXISTS job_profiles (
    id INTEGER PRIMARY KEY,
    url TEXT NOT NULL DEFAULT '',
    company TEXT NOT NULL DEFAULT '',
    title TEXT NOT NULL DEFAULT '',
    location TEXT NOT NULL DEFAULT '',
    seniority TEXT NOT NULL DEFAULT '',
    notes TEXT NOT NULL DEFAULT '',
    source_text TEXT NOT NULL,
    extracted_json TEXT NOT NULL,
    retrieved_at TEXT NOT NULL,
    updated_at TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS interview_preparations (
    id INTEGER PRIMARY KEY,
    profile_id INTEGER NOT NULL,
    job_id INTEGER,
    resume_id INTEGER,
    resume_checksum TEXT NOT NULL DEFAULT '',
    job_revision TEXT NOT NULL DEFAULT '',
    status TEXT NOT NULL,
    target_library_size INTEGER NOT NULL,
    completed_batches INTEGER NOT NULL DEFAULT 0,
    total_batches INTEGER NOT NULL DEFAULT 0,
    usage_json TEXT NOT NULL DEFAULT '{}',
    created_at TEXT NOT NULL,
    updated_at TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS questions (
    id INTEGER PRIMARY KEY,
    preparation_id INTEGER NOT NULL,
    canonical TEXT NOT NULL,
    intent TEXT NOT NULL DEFAULT '',
    category TEXT NOT NULL DEFAULT '',
    tier TEXT NOT NULL,
    confidence REAL NOT NULL DEFAULT 0,
    needs_more_info INTEGER NOT NULL DEFAULT 0,
    UNIQUE(preparation_id, canonical)
);
CREATE TABLE IF NOT EXISTS question_variants (
    id INTEGER PRIMARY KEY,
    question_id INTEGER NOT NULL,
    phrasing TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS prepared_answers (
    id INTEGER PRIMARY KEY,
    question_id INTEGER NOT NULL UNIQUE,
    detailed TEXT NOT NULL,
    spoken TEXT NOT NULL,
    approved INTEGER NOT NULL DEFAULT 0,
    version INTEGER NOT NULL DEFAULT 1,
    updated_at TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS answer_versions (
    id INTEGER PRIMARY KEY,
    answer_id INTEGER NOT NULL,
    detailed TEXT NOT NULL,
    spoken TEXT NOT NULL,
    version INTEGER NOT NULL,
    created_at TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS talking_points (
    id INTEGER PRIMARY KEY,
    answer_id INTEGER NOT NULL,
    position INTEGER NOT NULL,
    text TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS follow_up_relationships (
    id INTEGER PRIMARY KEY,
    preparation_id INTEGER NOT NULL,
    parent_question_id INTEGER NOT NULL,
    child_question_id INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS embedding_records (
    id INTEGER PRIMARY KEY,
    question_id INTEGER NOT NULL,
    model TEXT NOT NULL,
    dimensions INTEGER NOT NULL,
    vector BLOB NOT NULL,
    UNIQUE(question_id, model)
);
CREATE TABLE IF NOT EXISTS user_preferences (
    key TEXT PRIMARY KEY,
    value TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS conversation_sessions (
    id INTEGER PRIMARY KEY,
    preparation_id INTEGER,
    started_at TEXT NOT NULL,
    stopped_at TEXT,
    state TEXT NOT NULL,
    retain_transcript INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS transcript_segments (
    id INTEGER PRIMARY KEY,
    session_id INTEGER NOT NULL,
    item_id TEXT NOT NULL DEFAULT '',
    source TEXT NOT NULL DEFAULT '',
    text TEXT NOT NULL,
    interim INTEGER NOT NULL,
    created_at TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS question_matches (
    id INTEGER PRIMARY KEY,
    session_id INTEGER NOT NULL,
    question_id INTEGER,
    utterance TEXT NOT NULL,
    confidence REAL NOT NULL,
    created_at TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS refinement_results (
    id INTEGER PRIMARY KEY,
    session_id INTEGER NOT NULL,
    question_identifier TEXT NOT NULL,
    payload_json TEXT NOT NULL,
    created_at TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS usage_metrics (
    id INTEGER PRIMARY KEY,
    scope TEXT NOT NULL,
    model TEXT NOT NULL DEFAULT '',
    input_tokens INTEGER NOT NULL DEFAULT 0,
    output_tokens INTEGER NOT NULL DEFAULT 0,
    estimated_usd REAL NOT NULL DEFAULT 0,
    created_at TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_facts_profile ON candidate_facts(profile_id);
CREATE INDEX IF NOT EXISTS idx_questions_prep ON questions(preparation_id);
CREATE INDEX IF NOT EXISTS idx_followups_parent ON follow_up_relationships(parent_question_id);
CREATE VIRTUAL TABLE IF NOT EXISTS questions_fts USING fts5(question_id UNINDEXED, body);
)SQL";

}  // namespace

Database::Database(const QString &filePath, const QString &connectionName)
    : connectionName_(connectionName.isEmpty()
                          ? QStringLiteral("ic-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces))
                          : connectionName)
    , filePath_(filePath)
{
    QDir().mkpath(QFileInfo(filePath).absolutePath());
    auto db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName_);
    db.setDatabaseName(filePath);
    if (!db.open()) {
        error_ = db.lastError().text();
        return;
    }
    QSqlQuery q(db);
    q.exec(QStringLiteral("PRAGMA foreign_keys = ON"));
    if (!migrate())
        db.close();
}

Database::~Database()
{
    if (QSqlDatabase::contains(connectionName_)) {
        QSqlDatabase::database(connectionName_).close();
        QSqlDatabase::removeDatabase(connectionName_);
    }
}

bool Database::isOpen() const
{
    return QSqlDatabase::database(connectionName_).isOpen();
}

QString Database::errorString() const
{
    return error_;
}

QSqlDatabase Database::sql() const
{
    return QSqlDatabase::database(connectionName_);
}

int Database::schemaVersion() const
{
    QSqlQuery q(sql());
    if (!q.exec(QStringLiteral("SELECT MAX(version) FROM schema_migrations")) || !q.next())
        return 0;
    return q.value(0).toInt();
}

bool Database::columnExists(const QString &table, const QString &column) const
{
    QSqlQuery q(sql());
    if (!q.exec(QStringLiteral("PRAGMA table_info(%1)").arg(table)))
        return false;
    while (q.next()) {
        if (q.value(1).toString() == column)
            return true;
    }
    return false;
}

void Database::repairImportedProfileNames()
{
    QSqlQuery q(sql());
    if (!q.exec(QStringLiteral("SELECT id, name, summary FROM candidate_profiles")))
        return;
    while (q.next()) {
        const qint64 id = q.value(0).toLongLong();
        const QString name = q.value(1).toString();
        const QString summary = q.value(2).toString();
        const bool looksLikeDocument = name.contains(QLatin1Char('\n')) || name.size() > 80
                                        || (name.size() >= 40 && summary.size() > name.size() && summary.startsWith(name));
        if (!looksLikeDocument)
            continue;
        QSqlQuery update(sql());
        update.prepare(QStringLiteral(
            "UPDATE candidate_profiles SET name=?, summary=?, updated_at=? WHERE id=?"));
        update.addBindValue(QStringLiteral("Recovered profile %1").arg(id));
        const QString kept = summary.startsWith(name) ? summary : name + QStringLiteral("\n") + summary;
        update.addBindValue(kept.left(4000));
        update.addBindValue(nowIso());
        update.addBindValue(id);
        update.exec();
    }
}

bool Database::migrate()
{
    const int before = schemaVersion();
    if (before < 2 && !filePath_.isEmpty() && QFile::exists(filePath_) && QFileInfo(filePath_).size() > 0) {
        const QString backup = filePath_ + QStringLiteral(".bak-before-v2");
        if (!QFile::exists(backup))
            QFile::copy(filePath_, backup);
    }

    const QString schema = QString::fromUtf8(kSchema);
    for (const QString &statement : schema.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString sqlText = statement.trimmed();
        if (sqlText.isEmpty())
            continue;
        QSqlQuery q(sql());
        if (!q.exec(sqlText)) {
            error_ = q.lastError().text() + QStringLiteral(" while executing: ") + sqlText.left(120);
            return false;
        }
    }

    const auto addColumn = [this](const QString &table, const QString &column, const QString &definition) {
        if (columnExists(table, column))
            return true;
        QSqlQuery alter(sql());
        if (!alter.exec(QStringLiteral("ALTER TABLE %1 ADD COLUMN %2").arg(table, definition))) {
            error_ = alter.lastError().text();
            return false;
        }
        return true;
    };
    if (!addColumn(QStringLiteral("candidate_profiles"), QStringLiteral("active_resume_id"),
                   QStringLiteral("active_resume_id INTEGER")))
        return false;
    if (!addColumn(QStringLiteral("resume_documents"), QStringLiteral("stored_path"),
                   QStringLiteral("stored_path TEXT NOT NULL DEFAULT ''")))
        return false;
    if (!addColumn(QStringLiteral("resume_documents"), QStringLiteral("version_label"),
                   QStringLiteral("version_label TEXT NOT NULL DEFAULT ''")))
        return false;
    if (!addColumn(QStringLiteral("resume_documents"), QStringLiteral("parse_status"),
                   QStringLiteral("parse_status TEXT NOT NULL DEFAULT 'extracted'")))
        return false;
    if (!addColumn(QStringLiteral("resume_documents"), QStringLiteral("checksum"),
                   QStringLiteral("checksum TEXT NOT NULL DEFAULT ''")))
        return false;
    if (!addColumn(QStringLiteral("candidate_facts"), QStringLiteral("origin"),
                   QStringLiteral("origin TEXT NOT NULL DEFAULT 'resume'")))
        return false;
    if (!addColumn(QStringLiteral("interview_preparations"), QStringLiteral("resume_id"),
                   QStringLiteral("resume_id INTEGER")))
        return false;
    if (!addColumn(QStringLiteral("interview_preparations"), QStringLiteral("resume_checksum"),
                   QStringLiteral("resume_checksum TEXT NOT NULL DEFAULT ''")))
        return false;
    if (!addColumn(QStringLiteral("interview_preparations"), QStringLiteral("job_revision"),
                   QStringLiteral("job_revision TEXT NOT NULL DEFAULT ''")))
        return false;

    if (columnExists(QStringLiteral("job_profiles"), QStringLiteral("profile_id"))) {
        QSqlQuery fk(sql());
        fk.exec(QStringLiteral("PRAGMA foreign_keys = OFF"));
        QSqlQuery rebuild(sql());
        const QStringList steps = {
            QStringLiteral(
                "CREATE TABLE job_profiles_v2 ("
                "id INTEGER PRIMARY KEY,"
                "url TEXT NOT NULL DEFAULT '',"
                "company TEXT NOT NULL DEFAULT '',"
                "title TEXT NOT NULL DEFAULT '',"
                "location TEXT NOT NULL DEFAULT '',"
                "seniority TEXT NOT NULL DEFAULT '',"
                "notes TEXT NOT NULL DEFAULT '',"
                "source_text TEXT NOT NULL,"
                "extracted_json TEXT NOT NULL,"
                "retrieved_at TEXT NOT NULL,"
                "updated_at TEXT NOT NULL)"),
            QStringLiteral(
                "INSERT INTO job_profiles_v2(id, url, company, title, location, seniority, notes, source_text,"
                " extracted_json, retrieved_at, updated_at)"
                " SELECT id, url, company, title, location, seniority, '', source_text, extracted_json,"
                " retrieved_at, retrieved_at FROM job_profiles"),
            QStringLiteral("DROP TABLE job_profiles"),
            QStringLiteral("ALTER TABLE job_profiles_v2 RENAME TO job_profiles"),
        };
        for (const auto &step : steps) {
            if (!rebuild.exec(step)) {
                error_ = rebuild.lastError().text() + QStringLiteral(" while migrating jobs");
                fk.exec(QStringLiteral("PRAGMA foreign_keys = ON"));
                return false;
            }
        }
        fk.exec(QStringLiteral("PRAGMA foreign_keys = ON"));
    }

    QSqlQuery resumeIndex(sql());
    if (!resumeIndex.exec(QStringLiteral(
            "CREATE INDEX IF NOT EXISTS idx_resume_profile ON resume_documents(profile_id, checksum)"))) {
        error_ = resumeIndex.lastError().text();
        return false;
    }

    if (before < 2)
        repairImportedProfileNames();

    QSqlQuery version(sql());
    version.prepare(QStringLiteral("INSERT OR IGNORE INTO schema_migrations(version, applied_at) VALUES(1, ?)"));
    version.addBindValue(nowIso());
    version.exec();
    version.prepare(QStringLiteral("INSERT OR IGNORE INTO schema_migrations(version, applied_at) VALUES(2, ?)"));
    version.addBindValue(nowIso());
    version.exec();
    return true;
}

QString Database::defaultPath()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return base + QStringLiteral("/interview-copilot.sqlite");
}

qint64 Database::createProfile(const QString &name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        error_ = QStringLiteral("Enter a profile name.");
        return 0;
    }
    QSqlQuery existing(sql());
    existing.prepare(QStringLiteral("SELECT id FROM candidate_profiles WHERE lower(name)=lower(?)"));
    existing.addBindValue(trimmed);
    existing.exec();
    if (existing.next()) {
        error_ = QStringLiteral("A profile named %1 already exists.").arg(trimmed);
        return 0;
    }
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "INSERT INTO candidate_profiles(name, summary, created_at, updated_at) VALUES(?, ?, ?, ?)"));
    const auto ts = nowIso();
    q.addBindValue(trimmed);
    q.addBindValue(QStringLiteral(""));
    q.addBindValue(ts);
    q.addBindValue(ts);
    if (!q.exec()) {
        error_ = q.lastError().text();
        return 0;
    }
    return insertedId(q, sql());
}

bool Database::renameProfile(qint64 id, const QString &name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        error_ = QStringLiteral("Enter a profile name.");
        return false;
    }
    QSqlQuery existing(sql());
    existing.prepare(QStringLiteral("SELECT id FROM candidate_profiles WHERE lower(name)=lower(?) AND id<>?"));
    existing.addBindValue(trimmed);
    existing.addBindValue(id);
    existing.exec();
    if (existing.next()) {
        error_ = QStringLiteral("A profile named %1 already exists.").arg(trimmed);
        return false;
    }
    QSqlQuery q(sql());
    q.prepare(QStringLiteral("UPDATE candidate_profiles SET name=?, updated_at=? WHERE id=?"));
    q.addBindValue(trimmed);
    q.addBindValue(nowIso());
    q.addBindValue(id);
    if (!q.exec()) {
        error_ = q.lastError().text();
        return false;
    }
    return q.numRowsAffected() > 0;
}

bool Database::updateProfile(qint64 id, const QString &name, const QString &summary)
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral("UPDATE candidate_profiles SET name=?, summary=?, updated_at=? WHERE id=?"));
    q.addBindValue(name);
    q.addBindValue(summary);
    q.addBindValue(nowIso());
    q.addBindValue(id);
    return q.exec();
}

QVariantList Database::profiles() const
{
    QVariantList out;
    QSqlQuery q(sql());
    q.exec(QStringLiteral(
        "SELECT id, name, summary, updated_at FROM candidate_profiles "
        "WHERE name <> 'Question bank' ORDER BY updated_at DESC"));
    while (q.next()) {
        out.push_back(QVariantMap{
            {QStringLiteral("id"), q.value(0).toLongLong()},
            {QStringLiteral("name"), q.value(1).toString()},
            {QStringLiteral("summary"), q.value(2).toString()},
            {QStringLiteral("updatedAt"), q.value(3).toString()},
        });
    }
    return out;
}

qint64 Database::profileIdByName(const QString &name) const
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral("SELECT id FROM candidate_profiles WHERE name=? LIMIT 1"));
    q.addBindValue(name.trimmed());
    if (!q.exec() || !q.next())
        return 0;
    return q.value(0).toLongLong();
}

bool Database::profileExists(qint64 id) const
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral("SELECT 1 FROM candidate_profiles WHERE id=?"));
    q.addBindValue(id);
    return q.exec() && q.next();
}

qint64 Database::insertResume(qint64 profileId, const QString &filename, const QString &format, const QString &text,
                              const QString &limitation, const QString &storedPath, const QString &checksum,
                              const QString &parseStatus)
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "INSERT INTO resume_documents(profile_id, filename, format, extracted_text, limitation, imported_at,"
        " stored_path, version_label, parse_status, checksum)"
        " VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"));
    q.addBindValue(profileId);
    q.addBindValue(textOrEmpty(filename));
    q.addBindValue(textOrEmpty(format));
    q.addBindValue(textOrEmpty(text));
    q.addBindValue(textOrEmpty(limitation));
    q.addBindValue(nowIso());
    q.addBindValue(textOrEmpty(storedPath));
    q.addBindValue(QStringLiteral(""));
    q.addBindValue(textOrEmpty(parseStatus).isEmpty() ? QStringLiteral("extracted") : parseStatus);
    q.addBindValue(textOrEmpty(checksum));
    if (!q.exec()) {
        error_ = q.lastError().text();
        return 0;
    }
    const qint64 id = insertedId(q, sql());
    if (id > 0)
        setActiveResume(profileId, id);
    return id;
}

qint64 Database::resumeIdForChecksum(qint64 profileId, const QString &checksum) const
{
    if (checksum.isEmpty())
        return 0;
    QSqlQuery q(sql());
    q.prepare(QStringLiteral("SELECT id FROM resume_documents WHERE profile_id=? AND checksum=? ORDER BY id LIMIT 1"));
    q.addBindValue(profileId);
    q.addBindValue(checksum);
    if (!q.exec() || !q.next())
        return 0;
    return q.value(0).toLongLong();
}

QVariantList Database::resumesForProfile(qint64 profileId) const
{
    const qint64 active = activeResumeId(profileId);
    QVariantList out;
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "SELECT id, filename, format, imported_at, version_label, parse_status, checksum, stored_path, limitation"
        " FROM resume_documents WHERE profile_id=? ORDER BY id DESC"));
    q.addBindValue(profileId);
    q.exec();
    while (q.next()) {
        const qint64 id = q.value(0).toLongLong();
        out.push_back(QVariantMap{
            {QStringLiteral("id"), id},
            {QStringLiteral("filename"), q.value(1).toString()},
            {QStringLiteral("format"), q.value(2).toString()},
            {QStringLiteral("importedAt"), q.value(3).toString()},
            {QStringLiteral("versionLabel"), q.value(4).toString()},
            {QStringLiteral("parseStatus"), q.value(5).toString()},
            {QStringLiteral("checksum"), q.value(6).toString()},
            {QStringLiteral("storedPath"), q.value(7).toString()},
            {QStringLiteral("limitation"), q.value(8).toString()},
            {QStringLiteral("active"), id == active && active > 0},
        });
    }
    return out;
}

QVariantMap Database::resume(qint64 id) const
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "SELECT id, profile_id, filename, format, extracted_text, limitation, imported_at, stored_path,"
        " version_label, parse_status, checksum FROM resume_documents WHERE id=?"));
    q.addBindValue(id);
    if (!q.exec() || !q.next())
        return {};
    return QVariantMap{
        {QStringLiteral("id"), q.value(0).toLongLong()},
        {QStringLiteral("profileId"), q.value(1).toLongLong()},
        {QStringLiteral("filename"), q.value(2).toString()},
        {QStringLiteral("format"), q.value(3).toString()},
        {QStringLiteral("text"), q.value(4).toString()},
        {QStringLiteral("limitation"), q.value(5).toString()},
        {QStringLiteral("importedAt"), q.value(6).toString()},
        {QStringLiteral("storedPath"), q.value(7).toString()},
        {QStringLiteral("versionLabel"), q.value(8).toString()},
        {QStringLiteral("parseStatus"), q.value(9).toString()},
        {QStringLiteral("checksum"), q.value(10).toString()},
    };
}

bool Database::setActiveResume(qint64 profileId, qint64 resumeId)
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral("UPDATE candidate_profiles SET active_resume_id=?, updated_at=? WHERE id=?"));
    q.addBindValue(resumeId > 0 ? QVariant(resumeId) : QVariant());
    q.addBindValue(nowIso());
    q.addBindValue(profileId);
    if (!q.exec()) {
        error_ = q.lastError().text();
        return false;
    }
    return true;
}

qint64 Database::activeResumeId(qint64 profileId) const
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral("SELECT active_resume_id FROM candidate_profiles WHERE id=?"));
    q.addBindValue(profileId);
    if (!q.exec() || !q.next())
        return 0;
    return q.value(0).toLongLong();
}

bool Database::renameResume(qint64 id, const QString &label)
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral("UPDATE resume_documents SET version_label=? WHERE id=?"));
    q.addBindValue(textOrEmpty(label.trimmed()));
    q.addBindValue(id);
    return q.exec();
}

bool Database::updateResumeText(qint64 id, const QString &text, const QString &limitation, const QString &parseStatus)
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral("UPDATE resume_documents SET extracted_text=?, limitation=?, parse_status=? WHERE id=?"));
    q.addBindValue(textOrEmpty(text));
    q.addBindValue(textOrEmpty(limitation));
    q.addBindValue(textOrEmpty(parseStatus).isEmpty() ? QStringLiteral("extracted") : parseStatus);
    q.addBindValue(id);
    if (!q.exec()) {
        error_ = q.lastError().text();
        return false;
    }
    return true;
}

bool Database::deleteFactsForResume(qint64 resumeId)
{
    QSqlQuery facts(sql());
    facts.prepare(QStringLiteral("DELETE FROM candidate_facts WHERE source_document_id=? AND origin<>'supplementary'"));
    facts.addBindValue(resumeId);
    if (!facts.exec()) {
        error_ = facts.lastError().text();
        return false;
    }
    return true;
}

bool Database::deleteResume(qint64 id)
{
    const auto record = resume(id);
    if (record.isEmpty())
        return false;
    const qint64 profileId = record.value(QStringLiteral("profileId")).toLongLong();
    QSqlQuery facts(sql());
    facts.prepare(QStringLiteral("DELETE FROM candidate_facts WHERE source_document_id=? AND origin<>'supplementary'"));
    facts.addBindValue(id);
    facts.exec();
    QSqlQuery q(sql());
    q.prepare(QStringLiteral("DELETE FROM resume_documents WHERE id=?"));
    q.addBindValue(id);
    if (!q.exec()) {
        error_ = q.lastError().text();
        return false;
    }
    if (activeResumeId(profileId) == id) {
        QSqlQuery next(sql());
        next.prepare(QStringLiteral("SELECT id FROM resume_documents WHERE profile_id=? ORDER BY id DESC LIMIT 1"));
        next.addBindValue(profileId);
        next.exec();
        setActiveResume(profileId, next.next() ? next.value(0).toLongLong() : 0);
    }
    return true;
}

qint64 Database::insertFact(const FactRecord &fact)
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "INSERT INTO candidate_facts(profile_id, category, content, source_document_id, source_passage,"
        " confidence, verification_status, updated_at, origin) VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?)"));
    q.addBindValue(fact.profileId);
    q.addBindValue(textOrEmpty(fact.category));
    q.addBindValue(textOrEmpty(fact.content));
    q.addBindValue(fact.sourceDocumentId > 0 ? QVariant(fact.sourceDocumentId) : QVariant());
    q.addBindValue(textOrEmpty(fact.sourcePassage));
    q.addBindValue(fact.confidence);
    q.addBindValue(textOrEmpty(fact.verificationStatus));
    q.addBindValue(nowIso());
    q.addBindValue(fact.origin.isEmpty() ? QStringLiteral("resume") : fact.origin);
    if (!q.exec()) {
        error_ = q.lastError().text();
        return 0;
    }
    return insertedId(q, sql());
}

bool Database::updateFact(qint64 id, const QString &content, const QString &verificationStatus)
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "UPDATE candidate_facts SET content=?, verification_status=?, updated_at=? WHERE id=?"));
    q.addBindValue(content);
    q.addBindValue(verificationStatus);
    q.addBindValue(nowIso());
    q.addBindValue(id);
    return q.exec();
}

QVariantList Database::factsForProfile(qint64 profileId) const
{
    QVariantList out;
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "SELECT id, category, content, source_passage, confidence, verification_status"
        " FROM candidate_facts WHERE profile_id=? ORDER BY id"));
    q.addBindValue(profileId);
    q.exec();
    while (q.next()) {
        out.push_back(QVariantMap{
            {QStringLiteral("id"), q.value(0).toLongLong()},
            {QStringLiteral("category"), q.value(1).toString()},
            {QStringLiteral("content"), q.value(2).toString()},
            {QStringLiteral("sourcePassage"), q.value(3).toString()},
            {QStringLiteral("confidence"), q.value(4).toDouble()},
            {QStringLiteral("verificationStatus"), q.value(5).toString()},
        });
    }
    return out;
}

QVariantList Database::factsForContext(qint64 profileId, qint64 resumeId) const
{
    QVariantList out;
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "SELECT id, category, content, source_passage, confidence, verification_status, origin, source_document_id"
        " FROM candidate_facts WHERE profile_id=? AND verification_status<>'rejected'"
        " AND (origin='supplementary' OR source_document_id=?) ORDER BY id"));
    q.addBindValue(profileId);
    q.addBindValue(resumeId);
    q.exec();
    while (q.next()) {
        out.push_back(QVariantMap{
            {QStringLiteral("id"), q.value(0).toLongLong()},
            {QStringLiteral("category"), q.value(1).toString()},
            {QStringLiteral("content"), q.value(2).toString()},
            {QStringLiteral("sourcePassage"), q.value(3).toString()},
            {QStringLiteral("confidence"), q.value(4).toDouble()},
            {QStringLiteral("verificationStatus"), q.value(5).toString()},
            {QStringLiteral("origin"), q.value(6).toString()},
            {QStringLiteral("sourceDocumentId"), q.value(7).toLongLong()},
        });
    }
    return out;
}

qint64 Database::insertJob(const QString &url, const QString &company, const QString &title, const QString &location,
                           const QString &seniority, const QString &notes, const QString &sourceText,
                           const QString &extractedJson)
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "INSERT INTO job_profiles(url, company, title, location, seniority, notes, source_text,"
        " extracted_json, retrieved_at, updated_at) VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"));
    const auto ts = nowIso();
    q.addBindValue(textOrEmpty(url));
    q.addBindValue(textOrEmpty(company));
    q.addBindValue(textOrEmpty(title));
    q.addBindValue(textOrEmpty(location));
    q.addBindValue(textOrEmpty(seniority));
    q.addBindValue(textOrEmpty(notes));
    q.addBindValue(textOrEmpty(sourceText));
    q.addBindValue(textOrEmpty(extractedJson));
    q.addBindValue(ts);
    q.addBindValue(ts);
    if (!q.exec()) {
        error_ = q.lastError().text();
        return 0;
    }
    return insertedId(q, sql());
}

QVariantList Database::jobs() const
{
    QVariantList out;
    QSqlQuery q(sql());
    q.exec(QStringLiteral(
        "SELECT id, url, company, title, location, seniority, notes, source_text, retrieved_at, updated_at"
        " FROM job_profiles ORDER BY updated_at DESC"));
    while (q.next()) {
        const QString source = q.value(7).toString();
        QString preview = source.simplified();
        if (preview.size() > 180)
            preview = preview.left(177) + QStringLiteral("...");
        out.push_back(QVariantMap{
            {QStringLiteral("id"), q.value(0).toLongLong()},
            {QStringLiteral("url"), q.value(1).toString()},
            {QStringLiteral("company"), q.value(2).toString()},
            {QStringLiteral("title"), q.value(3).toString()},
            {QStringLiteral("location"), q.value(4).toString()},
            {QStringLiteral("seniority"), q.value(5).toString()},
            {QStringLiteral("notes"), q.value(6).toString()},
            {QStringLiteral("preview"), preview},
            {QStringLiteral("retrievedAt"), q.value(8).toString()},
            {QStringLiteral("updatedAt"), q.value(9).toString()},
        });
    }
    return out;
}

QVariantMap Database::job(qint64 id) const
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "SELECT id, url, company, title, location, seniority, notes, source_text, retrieved_at, updated_at"
        " FROM job_profiles WHERE id=?"));
    q.addBindValue(id);
    if (!q.exec() || !q.next())
        return {};
    return QVariantMap{
        {QStringLiteral("id"), q.value(0).toLongLong()},
        {QStringLiteral("url"), q.value(1).toString()},
        {QStringLiteral("company"), q.value(2).toString()},
        {QStringLiteral("title"), q.value(3).toString()},
        {QStringLiteral("location"), q.value(4).toString()},
        {QStringLiteral("seniority"), q.value(5).toString()},
        {QStringLiteral("notes"), q.value(6).toString()},
        {QStringLiteral("sourceText"), q.value(7).toString()},
        {QStringLiteral("retrievedAt"), q.value(8).toString()},
        {QStringLiteral("updatedAt"), q.value(9).toString()},
    };
}

qint64 Database::jobIdForUrl(const QString &url) const
{
    if (url.trimmed().isEmpty())
        return 0;
    QSqlQuery q(sql());
    q.prepare(QStringLiteral("SELECT id FROM job_profiles WHERE lower(url)=lower(?) ORDER BY id LIMIT 1"));
    q.addBindValue(url.trimmed());
    if (!q.exec() || !q.next())
        return 0;
    return q.value(0).toLongLong();
}

bool Database::updateJob(qint64 id, const QString &url, const QString &company, const QString &title,
                         const QString &location, const QString &notes, const QString &sourceText,
                         const QString &extractedJson)
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "UPDATE job_profiles SET url=?, company=?, title=?, location=?, notes=?, source_text=?,"
        " extracted_json=?, updated_at=? WHERE id=?"));
    q.addBindValue(textOrEmpty(url));
    q.addBindValue(textOrEmpty(company));
    q.addBindValue(textOrEmpty(title));
    q.addBindValue(textOrEmpty(location));
    q.addBindValue(textOrEmpty(notes));
    q.addBindValue(textOrEmpty(sourceText));
    q.addBindValue(textOrEmpty(extractedJson));
    q.addBindValue(nowIso());
    q.addBindValue(id);
    if (!q.exec()) {
        error_ = q.lastError().text();
        return false;
    }
    return true;
}

bool Database::deleteJob(qint64 id)
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral("DELETE FROM job_profiles WHERE id=?"));
    q.addBindValue(id);
    return q.exec();
}

qint64 Database::createPreparation(qint64 profileId, qint64 jobId, int targetLibrarySize, qint64 resumeId,
                                   const QString &resumeChecksum, const QString &jobRevision)
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "INSERT INTO interview_preparations(profile_id, job_id, resume_id, resume_checksum, job_revision, status,"
        " target_library_size, created_at, updated_at) VALUES(?, ?, ?, ?, ?, 'in_progress', ?, ?, ?)"));
    const auto ts = nowIso();
    q.addBindValue(profileId);
    q.addBindValue(jobId > 0 ? QVariant(jobId) : QVariant());
    q.addBindValue(resumeId > 0 ? QVariant(resumeId) : QVariant());
    q.addBindValue(textOrEmpty(resumeChecksum));
    q.addBindValue(textOrEmpty(jobRevision));
    q.addBindValue(targetLibrarySize);
    q.addBindValue(ts);
    q.addBindValue(ts);
    if (!q.exec()) {
        error_ = q.lastError().text();
        return 0;
    }
    return insertedId(q, sql());
}

qint64 Database::compatiblePreparation(qint64 profileId, qint64 resumeId, const QString &resumeChecksum,
                                       qint64 jobId) const
{
    if (profileId <= 0 || resumeId <= 0 || jobId <= 0 || resumeChecksum.isEmpty())
        return 0;
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "SELECT id FROM interview_preparations WHERE profile_id=? AND resume_id=? AND resume_checksum=?"
        " AND job_id=? ORDER BY id DESC LIMIT 1"));
    q.addBindValue(profileId);
    q.addBindValue(resumeId);
    q.addBindValue(resumeChecksum);
    q.addBindValue(jobId);
    if (!q.exec() || !q.next())
        return 0;
    return q.value(0).toLongLong();
}

bool Database::updatePreparationProgress(qint64 id, const QString &status, int completedBatches, int totalBatches,
                                         const QString &usageJson)
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "UPDATE interview_preparations SET status=?, completed_batches=?, total_batches=?, usage_json=?, updated_at=?"
        " WHERE id=?"));
    q.addBindValue(status);
    q.addBindValue(completedBatches);
    q.addBindValue(totalBatches);
    q.addBindValue(usageJson);
    q.addBindValue(nowIso());
    q.addBindValue(id);
    return q.exec();
}

QVariantMap Database::preparation(qint64 id) const
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "SELECT id, profile_id, job_id, status, target_library_size, completed_batches, total_batches, usage_json"
        " FROM interview_preparations WHERE id=?"));
    q.addBindValue(id);
    q.exec();
    if (!q.next())
        return {};
    return QVariantMap{
        {QStringLiteral("id"), q.value(0).toLongLong()},
        {QStringLiteral("profileId"), q.value(1).toLongLong()},
        {QStringLiteral("jobId"), q.value(2).toLongLong()},
        {QStringLiteral("status"), q.value(3).toString()},
        {QStringLiteral("targetLibrarySize"), q.value(4).toInt()},
        {QStringLiteral("completedBatches"), q.value(5).toInt()},
        {QStringLiteral("totalBatches"), q.value(6).toInt()},
        {QStringLiteral("usageJson"), q.value(7).toString()},
    };
}

QVariantList Database::preparationsForProfile(qint64 profileId) const
{
    QVariantList out;
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "SELECT id, status, target_library_size, completed_batches, total_batches, updated_at"
        " FROM interview_preparations WHERE profile_id=? ORDER BY id DESC"));
    q.addBindValue(profileId);
    q.exec();
    while (q.next()) {
        out.push_back(QVariantMap{
            {QStringLiteral("id"), q.value(0).toLongLong()},
            {QStringLiteral("status"), q.value(1).toString()},
            {QStringLiteral("targetLibrarySize"), q.value(2).toInt()},
            {QStringLiteral("completedBatches"), q.value(3).toInt()},
            {QStringLiteral("totalBatches"), q.value(4).toInt()},
            {QStringLiteral("updatedAt"), q.value(5).toString()},
        });
    }
    return out;
}

qint64 Database::upsertQuestion(const QuestionRecord &question)
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral("SELECT id FROM questions WHERE preparation_id=? AND canonical=?"));
    q.addBindValue(question.preparationId);
    q.addBindValue(question.canonical.trimmed());
    q.exec();
    qint64 questionId = 0;
    if (q.next()) {
        questionId = q.value(0).toLongLong();
        QSqlQuery u(sql());
        u.prepare(QStringLiteral(
            "UPDATE questions SET intent=?, category=?, tier=?, confidence=?, needs_more_info=? WHERE id=?"));
        u.addBindValue(question.intent);
        u.addBindValue(question.category);
        u.addBindValue(question.tier);
        u.addBindValue(question.confidence);
        u.addBindValue(question.needsMoreInfo ? 1 : 0);
        u.addBindValue(questionId);
        u.exec();
    } else {
        QSqlQuery ins(sql());
        ins.prepare(QStringLiteral(
            "INSERT INTO questions(preparation_id, canonical, intent, category, tier, confidence, needs_more_info)"
            " VALUES(?, ?, ?, ?, ?, ?, ?)"));
        ins.addBindValue(question.preparationId);
        ins.addBindValue(question.canonical.trimmed());
        ins.addBindValue(question.intent);
        ins.addBindValue(question.category);
        ins.addBindValue(question.tier);
        ins.addBindValue(question.confidence);
        ins.addBindValue(question.needsMoreInfo ? 1 : 0);
        if (!ins.exec()) {
            error_ = ins.lastError().text();
            return 0;
        }
        questionId = ins.lastInsertId().toLongLong();
    }

    QSqlQuery delVar(sql());
    delVar.prepare(QStringLiteral("DELETE FROM question_variants WHERE question_id=?"));
    delVar.addBindValue(questionId);
    delVar.exec();
    for (const auto &phrasing : question.variants) {
        if (phrasing.trimmed().isEmpty())
            continue;
        QSqlQuery variant(sql());
        variant.prepare(QStringLiteral("INSERT INTO question_variants(question_id, phrasing) VALUES(?, ?)"));
        variant.addBindValue(questionId);
        variant.addBindValue(phrasing.trimmed());
        variant.exec();
    }

    QSqlQuery ftsDel(sql());
    ftsDel.prepare(QStringLiteral("DELETE FROM questions_fts WHERE question_id=?"));
    ftsDel.addBindValue(questionId);
    ftsDel.exec();

    QString body = question.canonical;
    for (const auto &point : question.talkingPoints)
        Q_UNUSED(point);

    QSqlQuery ans(sql());
    ans.prepare(QStringLiteral("SELECT id, version, approved FROM prepared_answers WHERE question_id=?"));
    ans.addBindValue(questionId);
    ans.exec();
    qint64 answerId = 0;
    int version = 1;
    int approved = question.approved ? 1 : 0;
    if (ans.next()) {
        answerId = ans.value(0).toLongLong();
        version = ans.value(1).toInt() + 1;
        if (ans.value(2).toInt() == 1 && !question.approved)
            approved = 1;
        QSqlQuery hist(sql());
        hist.prepare(QStringLiteral(
            "INSERT INTO answer_versions(answer_id, detailed, spoken, version, created_at)"
            " SELECT id, detailed, spoken, version, ? FROM prepared_answers WHERE id=?"));
        hist.addBindValue(nowIso());
        hist.addBindValue(answerId);
        hist.exec();
        QSqlQuery upd(sql());
        upd.prepare(QStringLiteral(
            "UPDATE prepared_answers SET detailed=?, spoken=?, approved=?, version=?, updated_at=? WHERE id=?"));
        upd.addBindValue(textOrEmpty(question.detailed));
        upd.addBindValue(textOrEmpty(question.spoken));
        upd.addBindValue(approved);
        upd.addBindValue(version);
        upd.addBindValue(nowIso());
        upd.addBindValue(answerId);
        upd.exec();
        QSqlQuery dp(sql());
        dp.prepare(QStringLiteral("DELETE FROM talking_points WHERE answer_id=?"));
        dp.addBindValue(answerId);
        dp.exec();
    } else {
        QSqlQuery insA(sql());
        insA.prepare(QStringLiteral(
            "INSERT INTO prepared_answers(question_id, detailed, spoken, approved, version, updated_at)"
            " VALUES(?, ?, ?, ?, 1, ?)"));
        insA.addBindValue(questionId);
        insA.addBindValue(textOrEmpty(question.detailed));
        insA.addBindValue(textOrEmpty(question.spoken));
        insA.addBindValue(approved);
        insA.addBindValue(nowIso());
        insA.exec();
        answerId = insA.lastInsertId().toLongLong();
    }
    int pos = 0;
    for (const auto &point : question.talkingPoints) {
        QSqlQuery tp(sql());
        tp.prepare(QStringLiteral("INSERT INTO talking_points(answer_id, position, text) VALUES(?, ?, ?)"));
        tp.addBindValue(answerId);
        tp.addBindValue(pos++);
        tp.addBindValue(point);
        tp.exec();
        body += QLatin1Char('\n') + point;
    }
    QSqlQuery fts(sql());
    fts.prepare(QStringLiteral("INSERT INTO questions_fts(question_id, body) VALUES(?, ?)"));
    fts.addBindValue(questionId);
    fts.addBindValue(body);
    fts.exec();
    return questionId;
}

bool Database::saveTalkTrack(qint64 preparationId, qint64 questionId, const QString &canonical, const QString &spoken)
{
    const QString text = canonical.trimmed();
    if (questionId <= 0 || text.isEmpty())
        return false;
    auto database = sql();
    QSqlQuery owner(database);
    owner.prepare(QStringLiteral(
        "SELECT a.id FROM questions q LEFT JOIN prepared_answers a ON a.question_id=q.id"
        " WHERE q.id=? AND q.preparation_id=? AND q.tier='talk_track'"));
    owner.addBindValue(questionId);
    owner.addBindValue(preparationId);
    if (!owner.exec() || !owner.next()) {
        error_ = owner.lastError().isValid() ? owner.lastError().text()
                                             : QStringLiteral("That talk-track question is no longer in this preparation.");
        return false;
    }
    const qint64 answerId = owner.value(0).toLongLong();
    owner.finish();
    QSqlQuery clash(database);
    clash.prepare(QStringLiteral("SELECT id FROM questions WHERE preparation_id=? AND canonical=? AND id<>?"));
    clash.addBindValue(preparationId);
    clash.addBindValue(text);
    clash.addBindValue(questionId);
    if (!clash.exec()) {
        error_ = clash.lastError().text();
        return false;
    }
    if (clash.next()) {
        error_ = QStringLiteral("A question with that wording is already saved.");
        return false;
    }
    clash.finish();
    if (!database.transaction()) {
        error_ = database.lastError().text();
        return false;
    }
    QSqlQuery update(database);
    update.prepare(QStringLiteral("UPDATE questions SET canonical=? WHERE id=?"));
    update.addBindValue(text);
    update.addBindValue(questionId);
    if (!update.exec()) {
        error_ = update.lastError().text();
        database.rollback();
        return false;
    }
    const QString answer = textOrEmpty(spoken.trimmed());
    if (answerId > 0) {
        if (!updateAnswerText(answerId, answer, answer)) {
            error_ = QStringLiteral("The answer could not be saved.");
            database.rollback();
            return false;
        }
    } else {
        // Older blank talk-track questions may have no prepared answer row.
        QSqlQuery insertAnswer(database);
        insertAnswer.prepare(QStringLiteral(
            "INSERT INTO prepared_answers(question_id, detailed, spoken, approved, version, updated_at)"
            " VALUES(?, ?, ?, 0, 1, ?)"));
        insertAnswer.addBindValue(questionId);
        insertAnswer.addBindValue(answer);
        insertAnswer.addBindValue(answer);
        insertAnswer.addBindValue(nowIso());
        if (!insertAnswer.exec()) {
            error_ = insertAnswer.lastError().text();
            database.rollback();
            return false;
        }
    }
    QSqlQuery drop(sql());
    drop.prepare(QStringLiteral("DELETE FROM questions_fts WHERE question_id=?"));
    drop.addBindValue(questionId);
    drop.exec();
    QSqlQuery insert(sql());
    insert.prepare(QStringLiteral("INSERT INTO questions_fts(question_id, body) VALUES(?, ?)"));
    insert.addBindValue(questionId);
    insert.addBindValue(text);
    insert.exec();
    if (!database.commit()) {
        error_ = database.lastError().text();
        database.rollback();
        return false;
    }
    return true;
}

bool Database::setAnswerApproval(qint64 answerId, bool approved)
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral("UPDATE prepared_answers SET approved=?, updated_at=? WHERE id=?"));
    q.addBindValue(approved ? 1 : 0);
    q.addBindValue(nowIso());
    q.addBindValue(answerId);
    return q.exec();
}

bool Database::updateAnswer(qint64 answerId, const QString &spoken, const QString &detailed, const QStringList &points)
{
    QSqlQuery hist(sql());
    hist.prepare(QStringLiteral(
        "INSERT INTO answer_versions(answer_id, detailed, spoken, version, created_at)"
        " SELECT id, detailed, spoken, version, ? FROM prepared_answers WHERE id=?"));
    hist.addBindValue(nowIso());
    hist.addBindValue(answerId);
    hist.exec();
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "UPDATE prepared_answers SET spoken=?, detailed=?, version=version+1, approved=1, updated_at=? WHERE id=?"));
    q.addBindValue(spoken);
    q.addBindValue(detailed);
    q.addBindValue(nowIso());
    q.addBindValue(answerId);
    if (!q.exec())
        return false;
    QSqlQuery dp(sql());
    dp.prepare(QStringLiteral("DELETE FROM talking_points WHERE answer_id=?"));
    dp.addBindValue(answerId);
    dp.exec();
    int pos = 0;
    for (const auto &point : points) {
        QSqlQuery tp(sql());
        tp.prepare(QStringLiteral("INSERT INTO talking_points(answer_id, position, text) VALUES(?, ?, ?)"));
        tp.addBindValue(answerId);
        tp.addBindValue(pos++);
        tp.addBindValue(point);
        tp.exec();
    }
    return true;
}

bool Database::updateAnswerText(qint64 answerId, const QString &spoken, const QString &detailed)
{
    QSqlQuery hist(sql());
    hist.prepare(QStringLiteral(
        "INSERT INTO answer_versions(answer_id, detailed, spoken, version, created_at)"
        " SELECT id, detailed, spoken, version, ? FROM prepared_answers WHERE id=?"));
    hist.addBindValue(nowIso());
    hist.addBindValue(answerId);
    hist.exec();
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "UPDATE prepared_answers SET spoken=?, detailed=?, version=version+1, updated_at=? WHERE id=?"));
    q.addBindValue(spoken);
    q.addBindValue(detailed);
    q.addBindValue(nowIso());
    q.addBindValue(answerId);
    return q.exec();
}

QVector<QuestionRecord> Database::questionsForPreparation(qint64 preparationId) const
{
    QVector<QuestionRecord> out;
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "SELECT q.id, q.canonical, q.intent, q.category, q.tier, q.confidence, q.needs_more_info,"
        " a.id, a.spoken, a.detailed, a.approved"
        " FROM questions q LEFT JOIN prepared_answers a ON a.question_id=q.id"
        " WHERE q.preparation_id=? ORDER BY q.id"));
    q.addBindValue(preparationId);
    q.exec();
    while (q.next()) {
        QuestionRecord rec;
        rec.id = q.value(0).toLongLong();
        rec.preparationId = preparationId;
        rec.canonical = q.value(1).toString();
        rec.intent = q.value(2).toString();
        rec.category = q.value(3).toString();
        rec.tier = q.value(4).toString();
        rec.confidence = q.value(5).toDouble();
        rec.needsMoreInfo = q.value(6).toInt() != 0;
        rec.answerId = q.value(7).toLongLong();
        rec.spoken = q.value(8).toString();
        rec.detailed = q.value(9).toString();
        rec.approved = q.value(10).toInt() != 0;
        if (rec.answerId > 0) {
            QSqlQuery tp(sql());
            tp.prepare(QStringLiteral("SELECT text FROM talking_points WHERE answer_id=? ORDER BY position"));
            tp.addBindValue(rec.answerId);
            tp.exec();
            while (tp.next())
                rec.talkingPoints.push_back(tp.value(0).toString());
        }
        QSqlQuery parents(sql());
        parents.prepare(QStringLiteral(
            "SELECT parent_question_id FROM follow_up_relationships WHERE child_question_id=?"));
        parents.addBindValue(rec.id);
        parents.exec();
        while (parents.next())
            rec.parentIds.push_back(parents.value(0).toLongLong());
        QSqlQuery variants(sql());
        variants.prepare(QStringLiteral("SELECT phrasing FROM question_variants WHERE question_id=?"));
        variants.addBindValue(rec.id);
        variants.exec();
        while (variants.next())
            rec.variants.push_back(variants.value(0).toString());
        out.push_back(rec);
    }
    return out;
}

bool Database::deleteQuestion(qint64 questionId)
{
    if (questionId <= 0)
        return false;
    QSqlQuery answers(sql());
    answers.prepare(QStringLiteral("SELECT id FROM prepared_answers WHERE question_id=?"));
    answers.addBindValue(questionId);
    if (!answers.exec()) {
        error_ = answers.lastError().text();
        return false;
    }
    while (answers.next()) {
        const qint64 answerId = answers.value(0).toLongLong();
        QSqlQuery child(sql());
        child.prepare(QStringLiteral("DELETE FROM talking_points WHERE answer_id=?"));
        child.addBindValue(answerId);
        child.exec();
        child.prepare(QStringLiteral("DELETE FROM answer_versions WHERE answer_id=?"));
        child.addBindValue(answerId);
        child.exec();
    }
    QSqlQuery del(sql());
    del.prepare(QStringLiteral("DELETE FROM prepared_answers WHERE question_id=?"));
    del.addBindValue(questionId);
    del.exec();
    del.prepare(QStringLiteral("DELETE FROM question_variants WHERE question_id=?"));
    del.addBindValue(questionId);
    del.exec();
    del.prepare(QStringLiteral("DELETE FROM questions_fts WHERE question_id=?"));
    del.addBindValue(questionId);
    del.exec();
    del.prepare(QStringLiteral("DELETE FROM embedding_records WHERE question_id=?"));
    del.addBindValue(questionId);
    del.exec();
    del.prepare(QStringLiteral("DELETE FROM follow_up_relationships WHERE parent_question_id=? OR child_question_id=?"));
    del.addBindValue(questionId);
    del.addBindValue(questionId);
    del.exec();
    del.prepare(QStringLiteral("DELETE FROM questions WHERE id=?"));
    del.addBindValue(questionId);
    if (!del.exec()) {
        error_ = del.lastError().text();
        return false;
    }
    return true;
}

bool Database::retainQuestions(qint64 preparationId, const QVector<qint64> &keepIds)
{
    QVector<qint64> drop;
    QSqlQuery q(sql());
    q.prepare(QStringLiteral("SELECT id FROM questions WHERE preparation_id=?"));
    q.addBindValue(preparationId);
    if (!q.exec())
        return false;
    while (q.next()) {
        const qint64 id = q.value(0).toLongLong();
        if (!keepIds.contains(id))
            drop.push_back(id);
    }
    for (qint64 id : drop) {
        if (!deleteQuestion(id))
            return false;
    }
    return true;
}

void Database::replaceFollowUps(qint64 preparationId, const QVector<QPair<qint64, qint64>> &edges)
{
    QSqlQuery del(sql());
    del.prepare(QStringLiteral("DELETE FROM follow_up_relationships WHERE preparation_id=?"));
    del.addBindValue(preparationId);
    del.exec();
    for (const auto &edge : edges) {
        QSqlQuery q(sql());
        q.prepare(QStringLiteral(
            "INSERT INTO follow_up_relationships(preparation_id, parent_question_id, child_question_id)"
            " VALUES(?, ?, ?)"));
        q.addBindValue(preparationId);
        q.addBindValue(edge.first);
        q.addBindValue(edge.second);
        q.exec();
    }
}

void Database::storeEmbedding(qint64 questionId, const QString &model, const QVector<float> &vector)
{
    QByteArray blob(reinterpret_cast<const char *>(vector.constData()), int(vector.size() * sizeof(float)));
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "INSERT INTO embedding_records(question_id, model, dimensions, vector) VALUES(?, ?, ?, ?)"
        " ON CONFLICT(question_id, model) DO UPDATE SET dimensions=excluded.dimensions, vector=excluded.vector"));
    q.addBindValue(questionId);
    q.addBindValue(model);
    q.addBindValue(vector.size());
    q.addBindValue(blob);
    q.exec();
}

QHash<qint64, QVector<float>> Database::embeddings(const QString &model) const
{
    QHash<qint64, QVector<float>> out;
    QSqlQuery q(sql());
    q.prepare(QStringLiteral("SELECT question_id, dimensions, vector FROM embedding_records WHERE model=?"));
    q.addBindValue(model);
    if (!q.exec())
        return out;
    while (q.next()) {
        const int dimensions = q.value(1).toInt();
        const QByteArray blob = q.value(2).toByteArray();
        if (dimensions <= 0 || blob.size() != dimensions * int(sizeof(float)))
            continue;
        QVector<float> vector(dimensions);
        memcpy(vector.data(), blob.constData(), size_t(blob.size()));
        out.insert(q.value(0).toLongLong(), vector);
    }
    return out;
}

void Database::setPreference(const QString &key, const QString &value)
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral("INSERT INTO user_preferences(key, value) VALUES(?, ?)"
                             " ON CONFLICT(key) DO UPDATE SET value=excluded.value"));
    q.addBindValue(key);
    q.addBindValue(value);
    q.exec();
}

QString Database::preference(const QString &key, const QString &fallback) const
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral("SELECT value FROM user_preferences WHERE key=?"));
    q.addBindValue(key);
    q.exec();
    if (q.next())
        return q.value(0).toString();
    return fallback;
}

qint64 Database::startSession(qint64 preparationId, bool retainTranscript)
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "INSERT INTO conversation_sessions(preparation_id, started_at, state, retain_transcript)"
        " VALUES(?, ?, 'listening', ?)"));
    q.addBindValue(preparationId > 0 ? QVariant(preparationId) : QVariant());
    q.addBindValue(nowIso());
    q.addBindValue(retainTranscript ? 1 : 0);
    if (!q.exec())
        return 0;
    return q.lastInsertId().toLongLong();
}

bool Database::finishSession(qint64 sessionId)
{
    QSqlQuery retain(sql());
    retain.prepare(QStringLiteral("SELECT retain_transcript FROM conversation_sessions WHERE id=?"));
    retain.addBindValue(sessionId);
    retain.exec();
    const bool keep = retain.next() && retain.value(0).toInt() != 0;
    retain.finish();
    if (!keep) {
        QSqlQuery del(sql());
        del.prepare(QStringLiteral("DELETE FROM transcript_segments WHERE session_id=?"));
        del.addBindValue(sessionId);
        del.exec();
    }
    QSqlQuery q(sql());
    q.prepare(QStringLiteral("UPDATE conversation_sessions SET stopped_at=?, state='stopped' WHERE id=?"));
    q.addBindValue(nowIso());
    q.addBindValue(sessionId);
    return q.exec();
}

bool Database::insertTranscriptSegment(qint64 sessionId, const QString &itemId, const QString &source,
                                       const QString &text, bool interim)
{
    QSqlQuery retain(sql());
    retain.prepare(QStringLiteral("SELECT retain_transcript FROM conversation_sessions WHERE id=?"));
    retain.addBindValue(sessionId);
    retain.exec();
    if (!retain.next() || retain.value(0).toInt() == 0)
        return true;
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "INSERT INTO transcript_segments(session_id, item_id, source, text, interim, created_at)"
        " VALUES(?, ?, ?, ?, ?, ?)"));
    q.addBindValue(sessionId);
    q.addBindValue(itemId);
    q.addBindValue(source);
    q.addBindValue(text);
    q.addBindValue(interim ? 1 : 0);
    q.addBindValue(nowIso());
    return q.exec();
}

void Database::recordUsage(const QString &scope, const QString &model, int inputTokens, int outputTokens, double usd)
{
    QSqlQuery q(sql());
    q.prepare(QStringLiteral(
        "INSERT INTO usage_metrics(scope, model, input_tokens, output_tokens, estimated_usd, created_at)"
        " VALUES(?, ?, ?, ?, ?, ?)"));
    q.addBindValue(scope);
    q.addBindValue(model);
    q.addBindValue(inputTokens);
    q.addBindValue(outputTokens);
    q.addBindValue(usd);
    q.addBindValue(nowIso());
    q.exec();
}

QVariantMap Database::usageSummary() const
{
    QSqlQuery q(sql());
    q.exec(QStringLiteral(
        "SELECT COALESCE(SUM(input_tokens),0), COALESCE(SUM(output_tokens),0), COALESCE(SUM(estimated_usd),0)"
        " FROM usage_metrics"));
    QVariantMap out;
    if (q.next()) {
        out.insert(QStringLiteral("inputTokens"), q.value(0).toInt());
        out.insert(QStringLiteral("outputTokens"), q.value(1).toInt());
        out.insert(QStringLiteral("estimatedUsd"), q.value(2).toDouble());
    }
    return out;
}

bool Database::deleteProfile(qint64 profileId)
{
    QSqlQuery prepIds(sql());
    prepIds.prepare(QStringLiteral("SELECT id FROM interview_preparations WHERE profile_id=?"));
    prepIds.addBindValue(profileId);
    prepIds.exec();
    QList<qint64> preparations;
    while (prepIds.next())
        preparations.push_back(prepIds.value(0).toLongLong());
    for (const qint64 preparationId : preparations) {
        QSqlQuery follow(sql());
        follow.prepare(QStringLiteral("DELETE FROM follow_up_relationships WHERE preparation_id=?"));
        follow.addBindValue(preparationId);
        follow.exec();
        QSqlQuery questions(sql());
        questions.prepare(QStringLiteral("DELETE FROM questions WHERE preparation_id=?"));
        questions.addBindValue(preparationId);
        questions.exec();
    }
    QSqlQuery preps(sql());
    preps.prepare(QStringLiteral("DELETE FROM interview_preparations WHERE profile_id=?"));
    preps.addBindValue(profileId);
    preps.exec();
    QSqlQuery q(sql());
    q.prepare(QStringLiteral("DELETE FROM candidate_profiles WHERE id=?"));
    q.addBindValue(profileId);
    return q.exec();
}

}  // namespace ic
