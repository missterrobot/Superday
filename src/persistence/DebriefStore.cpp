#include "persistence/TrackerStore.h"
#include "persistence/TranscriptStore.h"
#include <QDateTime>
#include <QJsonDocument>
#include <QSqlError>
#include <QTextDocumentFragment>

namespace ic
{
namespace
{
void check(bool ok, const QString &message = "Open the completed interview again and unlock interview storage.")
{
    if (!ok)
        throw TrackerError{message};
}
QByteArray context(qint64 id, bool draft)
{
    return (draft ? QByteArray("debrief/") : QByteArray("review/")) + QByteArray::number(id);
}
} // namespace
bool TrackerStore::migrateDebriefs(QSqlDatabase db, QString &error)
{
    if (!db.transaction())
    {
        error = db.lastError().text();
        return false;
    }
    QSqlQuery q(db);
    const QStringList statements{
        "CREATE TABLE interview_debriefs (interview_id INTEGER PRIMARY KEY REFERENCES interviews(id) ON DELETE "
        "CASCADE, "
        "draft BLOB, approved BLOB)",
        "CREATE TRIGGER forget_recap BEFORE DELETE ON transcript_runs BEGIN "
        "UPDATE interview_debriefs SET draft=NULL WHERE interview_id IN "
        "(SELECT interview_id FROM interview_sessions WHERE session_id=OLD.session_id); END",
        "INSERT INTO schema_migrations(version,applied_at) VALUES(6,datetime('now'))"};
    for (const auto &s : statements)
        if (!q.exec(s))
        {
            error = q.lastError().text();
            db.rollback();
            return false;
        }
    if (db.commit())
        return true;
    error = db.lastError().text();
    db.rollback();
    return false;
}

DebriefInput TrackerStore::evidence(qint64 profile, qint64 app, qint64 meeting) const
{
    check(vault.unlocked());
    application(profile, app);
    one("SELECT id FROM interviews WHERE id=? AND app_id=? AND status='Completed'", {meeting, app});
    const auto sessions = rows("SELECT l.session_id,n.body FROM interview_sessions l LEFT JOIN call_notes n "
                               "ON n.session_id=l.session_id WHERE l.interview_id=? ORDER BY l.session_id",
                               {meeting});
    DebriefInput input;
    TranscriptStore history(db_.sql(), vault);
    bool covered = !sessions.isEmpty();
    int number = 0;
    for (auto &v : sessions)
    {
        auto s = v.toMap();
        const auto id = s["session_id"].toLongLong();
        auto record = history.read(profile, id);
        const QString session = QString("Session %1").arg(++number);
        const auto expiry = record["expires"].toLongLong();
        if (expiry && (!input.expires || expiry < input.expires))
            input.expires = expiry;
        bool call = false, mic = false;
        covered &= record["state"] == "Saved" && record["both"].toBool();
        const auto lines = record["lines"].toList();
        for (const auto &item : lines)
        {
            const auto l = item.toMap();
            if (l["gap"].toBool())
            {
                covered = false;
                continue;
            }
            const auto source = l["source"].toString();
            if (DebriefInput::interviewAudio(source) && !l["speaker"].toString().trimmed().isEmpty())
                input.speakers.insert(l["id"].toLongLong(), l["speaker"].toString().simplified());
            call |= DebriefInput::interviewAudio(source);
            mic |= source == "You";
            auto sec = l["start"].toLongLong() / 1000;
            const auto label =
                QString("%1 · %2 · %3:%4").arg(session, source).arg(sec / 60).arg(sec % 60, 2, 10, QChar('0'));
            input.add({{"session", id},
                       {"segment", l["id"]},
                       {"label", label},
                       {"source", source},
                       {"revision", l["revision"]}},
                      l["text"].toString());
        }
        covered &= call && mic;
        auto note = s["body"].toString();
        const QString marker = "superday:v1:encrypted:", html = "<!--superday-note-v1-->";
        if (note.startsWith(marker))
        {
            note = QString::fromUtf8(vault.read(QByteArray::fromBase64(note.mid(marker.size()).toLatin1()),
                                                "session:" + QByteArray::number(id)));
            check(!note.isEmpty(), "Could not verify a linked note.");
        }
        if (note.startsWith(html))
            note = QTextDocumentFragment::fromHtml(note.mid(html.size())).toPlainText();
        input.add({{"source", "Notes"}, {"label", session + " · Notes"}, {"session", id}}, note);
    }
    input.add({{"source", "Notes"}, {"label", "Interview notes"}}, privateData(meeting)["notes"].toString());
    input.finalize(covered);
    return input;
}
QVariantMap TrackerStore::reviewData(qint64 meeting, bool draft) const
{
    check(vault.unlocked());
    auto q = query("SELECT draft,approved FROM interview_debriefs WHERE interview_id=?", {meeting});
    if (!q.next())
        return {};
    auto blob = q.value(draft ? 0 : 1).toByteArray();
    if (blob.isEmpty())
        return {};
    auto doc = QJsonDocument::fromJson(vault.read(blob, context(meeting, draft)));
    check(doc.isObject(), "Could not verify this debrief. Check interview storage.");
    return doc.toVariant().toMap();
}
void TrackerStore::writeReview(qint64 meeting, bool draft, const QVariantMap &data)
{
    auto blob =
        vault.seal(QJsonDocument::fromVariant(data).toJson(QJsonDocument::Compact), context(meeting, draft));
    check(!blob.isEmpty());
    const QString field = draft ? "draft" : "approved";
    query(QString("INSERT INTO interview_debriefs(interview_id,%1) VALUES(?,?) "
                  "ON CONFLICT(interview_id) DO UPDATE SET %1=excluded.%1")
              .arg(field),
          {meeting, blob});
}
QVariantMap TrackerStore::debrief(qint64 profile, qint64 app, qint64 meeting, const DebriefInput &input) const
{
    application(profile, app);
    one("SELECT id FROM interviews WHERE id=? AND app_id=? AND status='Completed'", {meeting, app});
    auto draft = reviewData(meeting, true), review = reviewData(meeting, false);
    const bool stale = !draft.isEmpty() && draft["revision"] != input.revision;
    if (stale)
        draft.clear();
    auto decisions = review["decisions"].toMap();
    QVariantList suggestions;
    for (const auto &v : draft.value("tasks").toList())
        if (!decisions.contains(v.toMap()["key"].toString()))
            suggestions.append(v);
    draft["tasks"] = suggestions;
    draft["stale"] = stale;
    draft["takeaway"] = review["takeaway"];
    draft["count"] = input.lines.size();
    draft["complete"] = input.complete;
    draft["expires"] = input.expires;
    return draft;
}
void TrackerStore::saveDebrief(qint64 profile, qint64 app, qint64 meeting, const QVariantMap &draft)
{
    transaction(
        [&]
        {
            auto input = evidence(profile, app, meeting);
            check(!input.lines.isEmpty() && draft["revision"] == input.revision,
                  "Interview changed. Review the updated sources first.");
            writeReview(meeting, true, draft);
        });
}
void TrackerStore::reviewDebrief(qint64 profile, qint64 app, qint64 meeting, const QString &action,
                                 const QVariantMap &fields)
{
    transaction(
        [&]
        {
            application(profile, app);
            one("SELECT id FROM interviews WHERE id=? AND app_id=? AND status='Completed'", {meeting, app});
            auto review = reviewData(meeting, false);
            if (action == "takeaway")
            {
                review["takeaway"] = fields["text"].toString().trimmed();
            }
            else
            {
                auto decisions = review["decisions"].toMap();
                const auto key = fields["key"].toString();
                auto task = decisions.value(key).toMap();
                if (action == "complete" || action == "skip" || action == "snooze")
                {
                    check(task["state"] == "Pending");
                    if (action == "snooze")
                        task["due"] = QDateTime::currentSecsSinceEpoch() + 3600;
                    else
                        task["state"] = action == "complete" ? "Completed" : "Skipped";
                }
                else
                {
                    auto input = evidence(profile, app, meeting);
                    auto draft = debrief(profile, app, meeting, input);
                    check(input.revision == fields["revision"], "The evidence changed. Recreate the debrief.");
                    for (const auto &v : draft["tasks"].toList())
                        if (v.toMap()["key"] == key)
                            task = v.toMap();
                    check(!key.isEmpty() && !task.isEmpty() && !decisions.contains(key));
                    if (action == "dismiss")
                    {
                        task = {{"state", "Dismissed"}};
                    }
                    else
                    {
                        const auto text = fields["text"].toString().trimmed();
                        const auto owner = fields["owner"].toString();
                        check(action == "accept" && !text.isEmpty() && (owner == "You" || owner == "Firm"));
                        const auto date = fields["when"].toString().trimmed();
                        const auto time = QDateTime::fromString(date, "yyyy-MM-dd HH:mm");
                        check(date.isEmpty() || (time.isValid() && time.toString("yyyy-MM-dd HH:mm") == date &&
                                                 time.toSecsSinceEpoch() > 0),
                              "Use a local date and time like 2027-01-21 14:00 or leave the reminder blank.");
                        task = {{"owner", owner},
                                {"text", text},
                                {"state", "Pending"},
                                {"due", date.isEmpty() ? 0 : time.toSecsSinceEpoch()}};
                    }
                }
                decisions[key] = task;
                review["decisions"] = decisions;
            }
            writeReview(meeting, false, review);
        });
}
QVariantList TrackerStore::commitments(qint64 profile) const
{
    if (!vault.unlocked())
        return {};
    auto meetings = rows("SELECT i.id AS interview_id,i.app_id,i.round,j.company,j.title FROM interviews i "
                         "JOIN applications a ON a.id=i.app_id JOIN job_profiles j ON j.id=a.job_id "
                         "JOIN interview_debriefs d ON d.interview_id=i.id "
                         "WHERE a.profile_id=? AND i.status='Completed' AND d.approved IS NOT NULL",
                         {profile});
    QVariantList tasks;
    for (const auto &v : meetings)
    {
        const auto row = v.toMap();
        auto data = reviewData(row["interview_id"].toLongLong(), false)["decisions"].toMap();
        for (auto it = data.cbegin(); it != data.cend(); ++it)
        {
            auto task = it.value().toMap();
            if (task["state"] == "Dismissed")
                continue;
            task.insert(row);
            task["key"] = it.key();
            tasks.append(task);
        }
    }
    return tasks;
}
} // namespace ic
