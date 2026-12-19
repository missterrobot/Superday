#include "persistence/TranscriptStore.h"
#include "security/InterviewVault.h"
#include <QDateTime>
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>

namespace ic
{
namespace
{
const QString owned = "SELECT l.session_id FROM interview_sessions l JOIN interviews i ON i.id=l.interview_id "
                      "JOIN applications a ON a.id=i.app_id WHERE a.profile_id=? AND l.session_id=?";
bool execute(QSqlQuery &q, const QString &sql, const QVariantList &args)
{
    if (!q.prepare(sql))
        return false;
    for (const auto &v : args)
        q.addBindValue(v);
    return q.exec();
}
QByteArray purpose(qint64 session, int source, qint64 start, qint64 end, bool gap)
{
    return QString("speech/%1/%2/%3/%4/%5").arg(session).arg(source).arg(start).arg(end).arg(gap).toUtf8();
}
QByteArray content(const QString &text, const QString &speaker = {})
{
    return QJsonDocument::fromVariant(QVariantMap{{"text", text}, {"speaker", speaker}}).toJson(QJsonDocument::Compact);
}
bool validDays(int days) { return days == 0 || days == 1 || days == 7 || days == 30 || days == 90; }
} // namespace
bool TranscriptStore::migrate(QSqlDatabase db, QString &error)
{
    if (!db.transaction()) {
        error = db.lastError().text();
        return false;
    }
    QSqlQuery q(db);
    // Interrupted is the conservative crash marker until the last queued fragment is durable.
    const QString schema = R"SQL(
CREATE TABLE transcript_runs(
 session_id INTEGER PRIMARY KEY REFERENCES interview_sessions(session_id) ON DELETE CASCADE,
 both INTEGER NOT NULL, origin INTEGER NOT NULL, expires INTEGER,
 duration INTEGER NOT NULL DEFAULT 0, state TEXT NOT NULL DEFAULT 'Interrupted'
);
CREATE TABLE interview_speech(
 id INTEGER PRIMARY KEY AUTOINCREMENT,
 session_id INTEGER NOT NULL REFERENCES transcript_runs(session_id) ON DELETE CASCADE,
 source INTEGER NOT NULL, start_ms INTEGER NOT NULL, end_ms INTEGER NOT NULL,
 gap INTEGER NOT NULL, revision INTEGER NOT NULL DEFAULT 0, payload BLOB NOT NULL,
 UNIQUE(session_id,source,start_ms,end_ms,gap)
);
CREATE INDEX speech_by_time ON interview_speech(session_id,start_ms,id);
INSERT INTO schema_migrations(version,applied_at) VALUES(5,datetime('now'));
)SQL";
    for (const auto &sql : schema.split(';', Qt::SkipEmptyParts)) {
        if (!sql.trimmed().isEmpty() && !q.exec(sql)) {
            error = q.lastError().text();
            db.rollback();
            return false;
        }
    }
    if (db.commit())
        return true;
    error = db.lastError().text();
    db.rollback();
    return false;
}
bool TranscriptStore::expire(QSqlDatabase db, qint64 now)
{
    QSqlQuery q(db);
    return execute(q, "DELETE FROM transcript_runs WHERE expires<=?", {now});
}
bool TranscriptStore::begin(qint64 session, bool both, int days, qint64 now)
{
    QSqlQuery q(db_);
    return vault_.unlocked() && validDays(days) &&
           execute(q,
                   "INSERT INTO transcript_runs(session_id,both,origin,expires) SELECT s.id,?,?,? "
                   "FROM conversation_sessions s JOIN interview_sessions l ON l.session_id=s.id "
                   "WHERE s.id=? AND s.kind='live' AND s.retain_transcript=1 AND s.stopped_at IS NULL",
                   {int(both), now, days ? QVariant(now + days * 86400LL) : QVariant(), session}) &&
           q.numRowsAffected() == 1;
}
bool TranscriptStore::append(qint64 session, int source, qint64 start, qint64 end, const QString &text, bool gap)
{
    if (text.trimmed().isEmpty() || source < Zoom || source > Computer || start < 0 || end < start)
        return false;
    auto data = vault_.seal(content(text), purpose(session, source, start, end, gap));
    QSqlQuery q(db_);
    return !data.isEmpty() &&
           execute(q,
                   "INSERT INTO interview_speech(session_id,source,start_ms,end_ms,gap,payload) "
                   "SELECT session_id,?,?,?,?,? FROM transcript_runs WHERE session_id=? AND state='Interrupted' AND "
                   "(both=1 OR ?=0) "
                   "ON CONFLICT(session_id,source,start_ms,end_ms,gap) DO UPDATE SET payload=excluded.payload WHERE "
                   "revision=0",
                   {source, start, end, int(gap), data, session, int(source == Microphone)}) &&
           q.numRowsAffected() == 1;
}
bool TranscriptStore::finish(qint64 session, bool partial, qint64 duration)
{
    QSqlQuery q(db_);
    return execute(q, "UPDATE transcript_runs SET duration=?,state=? WHERE session_id=? AND state='Interrupted'",
                   {duration, partial ? "Partial" : "Saved", session}) &&
           q.numRowsAffected() == 1;
}
QVariantMap TranscriptStore::read(qint64 profile, qint64 session) const
{
    QSqlQuery q(db_);
    if (!execute(q,
                 "SELECT state,both,origin,expires,duration FROM transcript_runs WHERE session_id IN (" + owned +
                     ") AND (expires IS NULL OR expires>?)",
                 {profile, session, QDateTime::currentSecsSinceEpoch()}) ||
        !q.next())
        return {};
    QVariantMap result{{"state", q.value(0)},
                       {"both", q.value(1)},
                       {"origin", q.value(2)},
                       {"expires", q.value(3)},
                       {"duration", q.value(4)}};
    if (!vault_.unlocked()) {
        result["state"] = "Locked";
        return result;
    }
    if (!execute(q,
                 "SELECT id,source,start_ms,end_ms,gap,revision,payload FROM interview_speech WHERE session_id=? ORDER "
                 "BY start_ms,id",
                 {session}))
        return {};
    QVariantList entries;
    while (q.next()) {
        auto source = q.value(1).toInt();
        auto start = q.value(2).toLongLong(), end = q.value(3).toLongLong();
        bool gap = q.value(4).toBool();
        auto doc =
            QJsonDocument::fromJson(vault_.read(q.value(6).toByteArray(), purpose(session, source, start, end, gap)));
        auto row = doc.toVariant().toMap();
        if (!doc.isObject()) {
            gap = true;
            row["text"] = "This section could not be verified.";
            result["state"] = "Partial";
        }
        row["id"] = q.value(0);
        row["source"] = source == Microphone ? "You" : source == Computer ? "PC output" : "Zoom";
        if (source != Microphone)
            result["audioSource"] = row["source"];
        row["start"] = start;
        row["end"] = end;
        row["gap"] = gap;
        row["revision"] = q.value(5);
        entries.append(row);
    }
    result["lines"] = entries;
    return result;
}
bool TranscriptStore::correct(qint64 profile, qint64 session, qint64 segment, const QString &text,
                              const QString &speaker)
{
    QSqlQuery q(db_);
    if (text.trimmed().isEmpty() ||
        !execute(q,
                 "SELECT source,start_ms,end_ms FROM interview_speech WHERE id=? AND gap=0 AND session_id IN (" +
                     owned + ")",
                 {segment, profile, session}) ||
        !q.next())
        return false;
    auto data =
        vault_.seal(content(text.trimmed(), speaker.trimmed().left(80)),
                    purpose(session, q.value(0).toInt(), q.value(1).toLongLong(), q.value(2).toLongLong(), false));
    q.finish();
    return !data.isEmpty() &&
           execute(q, "UPDATE interview_speech SET payload=?, revision=revision+1 WHERE id=? AND session_id=?",
                   {data, segment, session}) &&
           q.numRowsAffected() == 1;
}
bool TranscriptStore::retain(qint64 profile, qint64 session, int days)
{
    QSqlQuery q(db_);
    const auto now = QDateTime::currentSecsSinceEpoch();
    return validDays(days) &&
           execute(q,
                   "UPDATE transcript_runs SET expires=? WHERE session_id IN (" + owned +
                       ") AND (expires IS NULL OR expires>?)",
                   {days ? QVariant(now + days * 86400LL) : QVariant(), profile, session, now}) &&
           q.numRowsAffected() == 1;
}
bool TranscriptStore::remove(qint64 profile, qint64 session)
{
    QSqlQuery q(db_);
    return execute(q, "DELETE FROM transcript_runs WHERE session_id IN (" + owned + ")", {profile, session}) &&
           q.numRowsAffected() == 1;
}
} // namespace ic
