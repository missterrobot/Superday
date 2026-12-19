#include "persistence/TrackerStore.h"
#include "persistence/TranscriptStore.h"
#include "calendar/EventLinks.h"
#include "calendar/ThankYou.h"
#include "conversation/TalkTrackTemplates.h"
#include <QDateTime>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSqlRecord>
#include <QSet>
#include <QSqlError>
#include <QTimeZone>
#include <algorithm>
#include <utility>

namespace ic
{
namespace
{
const QStringList stages{"Applied", "Interviewing", "Offer", "Accepted", "Rejected", "Withdrawn"};
void require(bool ok, const QString &reason)
{
    if (!ok)
        throw TrackerError{reason};
}
QByteArray purpose(qint64 id) { return "meeting:" + QByteArray::number(id); }
} // namespace

bool TrackerStore::migrate(QSqlDatabase db, QString &error)
{
    // Existing workspaces stay untracked until the user starts an application.
    const QString schema = R"SQL(
ALTER TABLE conversation_sessions ADD COLUMN kind TEXT NOT NULL DEFAULT 'live';
ALTER TABLE conversation_sessions ADD COLUMN owner_profile INTEGER REFERENCES candidate_profiles(id) ON DELETE SET NULL;
ALTER TABLE conversation_sessions ADD COLUMN owner_job INTEGER REFERENCES job_profiles(id) ON DELETE SET NULL;
CREATE TABLE applications (
 id INTEGER PRIMARY KEY AUTOINCREMENT,
 profile_id INTEGER NOT NULL REFERENCES candidate_profiles(id) ON DELETE CASCADE,
 job_id INTEGER NOT NULL REFERENCES job_profiles(id) ON DELETE CASCADE,
 cycle INTEGER NOT NULL, stage TEXT NOT NULL DEFAULT 'Applied', round TEXT NOT NULL DEFAULT 'Round 1',
 archived INTEGER NOT NULL DEFAULT 0, selected INTEGER NOT NULL DEFAULT 1,
 UNIQUE(profile_id, job_id, cycle)
);
CREATE UNIQUE INDEX selected_cycle ON applications(profile_id, job_id) WHERE selected=1;
ALTER TABLE interview_preparations ADD COLUMN application_id INTEGER;
CREATE INDEX preparation_cycle ON interview_preparations(application_id,resume_id);
CREATE TABLE interviews (
 id INTEGER PRIMARY KEY AUTOINCREMENT,
 app_id INTEGER NOT NULL REFERENCES applications(id) ON DELETE CASCADE,
 round TEXT NOT NULL, status TEXT NOT NULL, scheduled INTEGER, started INTEGER, ended INTEGER,
 zone TEXT NOT NULL, private_data BLOB
);
CREATE INDEX interviews_by_application ON interviews(app_id);
CREATE TABLE interview_sessions (
 session_id INTEGER PRIMARY KEY REFERENCES conversation_sessions(id) ON DELETE CASCADE,
 interview_id INTEGER NOT NULL REFERENCES interviews(id) ON DELETE CASCADE
);
CREATE TABLE thank_yous (
 id INTEGER PRIMARY KEY AUTOINCREMENT,
 interview_id INTEGER NOT NULL REFERENCES interviews(id) ON DELETE CASCADE,
 recipient INTEGER NOT NULL, due INTEGER NOT NULL, state TEXT NOT NULL DEFAULT 'Pending',
 UNIQUE(interview_id,recipient)
);
CREATE TABLE anticipated_questions (
 id INTEGER PRIMARY KEY AUTOINCREMENT,
 app_id INTEGER NOT NULL REFERENCES applications(id) ON DELETE CASCADE,
 round TEXT NOT NULL, normalized TEXT NOT NULL, wording TEXT NOT NULL, reason TEXT NOT NULL,
 revision TEXT NOT NULL, state TEXT NOT NULL DEFAULT 'Suggested',
 question_id INTEGER REFERENCES questions(id) ON DELETE SET NULL,
 UNIQUE(app_id,round,normalized)
);
CREATE INDEX by_linked_question ON anticipated_questions(app_id,question_id);
INSERT INTO schema_migrations(version,applied_at) VALUES(4,datetime('now'));
)SQL";
    if (!db.transaction()) {
        error = db.lastError().text();
        return false;
    }
    for (const auto &statement : schema.split(';', Qt::SkipEmptyParts)) {
        if (statement.trimmed().isEmpty())
            continue;
        QSqlQuery q(db);
        if (!q.exec(statement)) {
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

QSqlQuery TrackerStore::query(const QString &sql, const QVariantList &args) const
{
    QSqlQuery q(db_.sql());
    if (!q.prepare(sql))
        throw TrackerError{q.lastError().text()};
    for (const auto &arg : args)
        q.addBindValue(arg);
    if (!q.exec())
        throw TrackerError{q.lastError().text()};
    return q;
}

QVariantList TrackerStore::rows(const QString &sql, const QVariantList &args) const
{
    QVariantList result;
    auto q = query(sql, args);
    while (q.next()) {
        QVariantMap row;
        const auto record = q.record();
        for (int i = 0; i < record.count(); ++i)
            row.insert(record.fieldName(i), q.value(i));
        result.append(row);
    }
    return result;
}

QVariantMap TrackerStore::one(const QString &sql, const QVariantList &args) const
{
    auto result = rows(sql, args);
    require(result.size() == 1, "This item is no longer available for this candidate.");
    return result.first().toMap();
}

void TrackerStore::transaction(const std::function<void()> &action)
{
    auto db = db_.sql();
    require(db.transaction(), "Could not start a database update.");
    try {
        action();
        require(db.commit(), "Could not save changes.");
    } catch (...) {
        db.rollback();
        throw;
    }
}

QVariantMap TrackerStore::application(qint64 profile, qint64 id) const
{
    return one("SELECT * FROM applications WHERE profile_id=? AND id=?", {profile, id});
}

QVariantList TrackerStore::applications(qint64 profile) const
{
    return rows("SELECT a.*, j.company, j.title, j.updated_at, "
                "(SELECT MIN(scheduled) FROM interviews i WHERE i.app_id=a.id AND i.status='Scheduled') AS upcoming,"
                "(SELECT MAX(ended) FROM interviews i WHERE i.app_id=a.id) AS lastCall,"
                "(SELECT MIN(due) FROM thank_yous t JOIN interviews i ON t.interview_id=i.id "
                "WHERE i.app_id=a.id AND t.state='Pending' AND i.status='Completed') AS due "
                "FROM applications a JOIN job_profiles j ON j.id=a.job_id WHERE a.profile_id=? "
                "ORDER BY a.archived, min(coalesce(upcoming,9999999999),coalesce(due,9999999999)),a.id DESC",
                {profile});
}

QVariantList TrackerStore::schedule(qint64 profile) const
{
    // Keep the month view independent of the open role. Private notes, contacts and
    // Google identifiers are only needed when the user opens an interview.
    auto result = rows("SELECT i.id,i.app_id,i.round,i.status,coalesce(i.started,i.scheduled,i.ended) AS at, "
                "a.cycle,a.archived,j.company,j.title,c.interview_id IS NOT NULL AS linked, "
                "p.interview_id IS NOT NULL AS pendingPost,i.minutes "
                "FROM interviews i JOIN applications a ON a.id=i.app_id "
                "JOIN job_profiles j ON j.id=a.job_id LEFT JOIN calendar_links c ON c.interview_id=i.id "
                "LEFT JOIN calendar_posts p ON p.interview_id=i.id "
                "WHERE a.profile_id=? AND coalesce(i.started,i.scheduled,i.ended) IS NOT NULL "
                "ORDER BY at,i.id", {profile});
    const auto other = plannerItems(profile);
    if (!other.isEmpty()) {
        result.append(other);
        std::stable_sort(result.begin(), result.end(), [](const QVariant &a, const QVariant &b) {
            return a.toMap()["at"].toLongLong() < b.toMap()["at"].toLongLong();
        });
    }
    return result;
}

qint64 TrackerStore::track(qint64 profile, qint64 job)
{
    qint64 id = 0;
    transaction([&] { id = trackJob(profile, job); });
    return id;
}

qint64 TrackerStore::trackJob(qint64 profile, qint64 job)
{
    query("UPDATE applications SET selected=0 WHERE profile_id=? AND job_id=?", {profile, job});
    auto q = query("INSERT INTO applications(profile_id,job_id,cycle) SELECT ?,?,coalesce(max(cycle),0)+1 "
                   "FROM applications WHERE profile_id=? AND job_id=?",
                   {profile, job, profile, job});
    const auto id = q.lastInsertId().toLongLong();
    query("UPDATE interview_preparations SET application_id=? WHERE profile_id=? AND job_id=? AND application_id "
          "IS NULL",
          {id, profile, job});
    return id;
}

void TrackerStore::select(qint64 profile, qint64 id)
{
    const auto a = application(profile, id);
    transaction([&] {
        query("UPDATE applications SET selected=0 WHERE profile_id=? AND job_id=?", {profile, a["job_id"]});
        query("UPDATE applications SET selected=1 WHERE id=?", {id});
    });
}

void TrackerStore::update(qint64 profile, qint64 id, const QString &stage, const QString &round, bool archived)
{
    application(profile, id);
    require(stages.contains(stage) && !round.trimmed().isEmpty(), "Choose a stage and enter a round.");
    query("UPDATE applications SET stage=?,round=?,archived=? WHERE id=?", {stage, round.trimmed(), int(archived), id});
}

void TrackerStore::savePrivate(qint64 id, const QVariantMap &content)
{
    const auto sealed = vault.seal(QJsonDocument::fromVariant(content).toJson(QJsonDocument::Compact), purpose(id));
    require(!sealed.isEmpty(), "Unlock interview storage before saving private details.");
    query("UPDATE interviews SET private_data=? WHERE id=?", {sealed, id});
}

QVariantMap TrackerStore::privateData(qint64 id) const
{
    const auto sealed = one("SELECT private_data FROM interviews WHERE id=?", {id})["private_data"].toByteArray();
    if (sealed.isEmpty())
        return {};
    const auto doc = QJsonDocument::fromJson(vault.read(sealed, purpose(id)));
    require(doc.isObject(),
            "Cannot open private details. Unlock interview storage or restore the correct recovery passphrase.");
    return doc.toVariant().toMap();
}

qint64 TrackerStore::scheduledNow(const QVariantList &meetings, qint64 now)
{
    qint64 match = 0;
    for (const auto &entry : meetings) {
        const auto meeting = entry.toMap();
        const auto start = meeting["scheduled"].toLongLong();
        if (meeting["status"] != "Scheduled" || meeting["calendar"].toMap()["cancelled"].toBool()
            || !start || now < start || now >= start + meeting["minutes"].toLongLong() * 60)
            continue;
        if (match)
            return 0; // Overlapping calls require an explicit choice.
        match = meeting["id"].toLongLong();
    }
    return match;
}

QVariantList TrackerStore::meetings(qint64 profile, qint64 app) const
{
    application(profile, app);
    auto result = rows("SELECT i.id,round,status,scheduled,started,ended,zone,minutes,private_data IS NOT NULL AS secured, "
                       "EXISTS(SELECT 1 FROM calendar_posts WHERE interview_id=i.id) AS pendingPost, "
                       "c.payload AS linked FROM interviews i LEFT JOIN calendar_links c ON c.interview_id=i.id "
                       "WHERE app_id=? ORDER BY coalesce(started,scheduled,ended) DESC,i.id DESC",
                       {app});
    for (auto &item : result) {
        auto row = item.toMap();
        auto id = row["id"].toLongLong();
        const auto payload = row.take("linked").toByteArray();
        row["hasCalendar"] = !payload.isEmpty();
        if (!payload.isEmpty() && vault.unlocked()) {
            try {
                const auto link = calendarLink(profile, id, payload);
                row["calendar"] = QVariantMap{{"checked", link["checked"]}, {"cancelled", link["cancelled"]},
                                              {"start", link["start"]}, {"revision", link["revision"]}};
            } catch (const TrackerError &) {
                // A damaged optional link must not hide the interview or its local notes.
                row["calendarUnavailable"] = true;
            }
        }
        if (row["secured"].toBool() && vault.unlocked()) {
            // Only the follow-up view needs mail details. Keep drafts and send
            // receipts out of the contact list used by the interview editor.
            const auto content = privateData(id);
            QVariantList contacts;
            for (const auto &v : content["people"].toList()) {
                const auto person = v.toMap();
                contacts.append(QVariantMap{{"name", person.value("name")}, {"email", person.value("email")},
                                            {"role", person.value("role")}});
            }
            row["people"] = contacts;
            row["notes"] = content.value("notes");
            row["emailLink"] = content.value("emailLink");
        }
        if (vault.unlocked())
            row["takeaway"] = reviewData(id, false).value("takeaway");
        row["sessions"] =
            rows("SELECT s.id,s.started_at,s.stopped_at,n.body,r.state AS transcriptState,r.expires FROM interview_sessions l "
                 "JOIN conversation_sessions s ON s.id=l.session_id LEFT JOIN call_notes n ON n.session_id=s.id "
                 "LEFT JOIN transcript_runs r ON r.session_id=s.id AND (r.expires IS NULL OR r.expires>unixepoch()) "
                 "WHERE l.interview_id=? ORDER BY s.id",
                 {id});
        item = row;
    }
    return result;
}

QVariantList TrackerStore::tasks(qint64 profile) const
{
    auto result =
        rows("SELECT t.*,i.app_id,i.round,j.company,j.title,i.private_data IS NOT NULL AS secured "
             "FROM thank_yous t JOIN interviews i ON i.id=t.interview_id JOIN applications a ON i.app_id=a.id "
             "JOIN job_profiles j ON a.job_id=j.id WHERE a.profile_id=? AND i.status='Completed' "
             "ORDER BY t.due,t.id",
             {profile});
    for (auto &item : result) {
        auto row = item.toMap();
        if (vault.unlocked()) {
            auto person = privateData(row["interview_id"].toLongLong())["people"]
                              .toList()
                              .value(row["recipient"].toInt())
                              .toMap();
            row.insert(person);
        }
        item = row;
    }
    return result;
}

void TrackerStore::schedule(qint64 id, qint64 ended)
{
    const int count = std::max(1, int(privateData(id)["people"].toList().size()));
    for (int i = 0; i < count; ++i)
        query("INSERT INTO thank_yous(interview_id,recipient,due) VALUES(?,?,?) "
              "ON CONFLICT(interview_id,recipient) DO UPDATE SET due=excluded.due WHERE state='Pending'",
              {id, i, ended + 3 * 3600});
}

qint64 TrackerStore::saveMeeting(qint64 profile, qint64 app, const QVariantMap &data)
{
    auto id = data["id"].toLongLong();
    if (app || id) {
        auto role = application(profile, app);
        require(id || !role["archived"].toBool(), "Choose an active opportunity.");
    }
    const QString round = data["round"].toString().trimmed(), state = data["status"].toString();
    const auto when = data["when"].toLongLong();
    const auto now = QDateTime::currentSecsSinceEpoch();
    require(!round.isEmpty() && when > 0, "Enter a round and a valid date and time.");
    require(state == "Scheduled" || state == "Completed", "Choose the interview type.");
    require(state != "Completed" || when <= now, "A past interview must have already ended.");
    QVariantList people;
    QSet<QString> seen;
    for (const auto &v : data["people"].toList()) {
        const auto p = v.toMap();
        const auto name = p["name"].toString().trimmed(), email = p["email"].toString().trimmed();
        if (name.isEmpty() && email.isEmpty())
            continue;
        const auto identity = (email.isEmpty() ? name : email).toCaseFolded();
        require(!seen.contains(identity), "Remove the duplicate interviewer.");
        seen.insert(identity);
        people.append(QVariantMap{{"name", name}, {"email", email}, {"role", p["role"].toString().trimmed()}});
    }
    transaction([&] {
        QVariantMap content;
        if (!app)
            app = calendarApplication(profile, data["firm"].toMap(), round);
        if (!id) {
            id = query("INSERT INTO interviews(app_id,round,status,scheduled,ended,zone) VALUES(?,?,?,?,?,?)",
                       {app, round, state, state == "Scheduled" ? QVariant(when) : QVariant(),
                        state == "Completed" ? QVariant(when) : QVariant(),
                        QString::fromUtf8(QTimeZone::systemTimeZoneId())})
                     .lastInsertId()
                     .toLongLong();
        } else {
            const auto old = one("SELECT status FROM interviews WHERE id=? AND app_id=?", {id, app});
            require(old["status"] == state, "The meeting status changed. Reopen it before editing.");
            content = privateData(id);
            const auto previous = content["people"].toList();
            if (state == "Completed" && !previous.isEmpty() && people.size() < previous.size()) {
                if (previous.size() == 1 && previous.first().toMap()["name"].toString().isEmpty() &&
                    previous.first().toMap()["email"].toString().isEmpty())
                    people = previous;
                else
                    throw TrackerError{"Keep the existing recipients of completed follow-ups."};
            }
            for (int i = 0; i < std::min(previous.size(), people.size()); ++i) {
                auto person = people[i].toMap();
                const auto before = previous[i].toMap();
                if (state == "Completed" &&
                    (!before["name"].toString().isEmpty() || !before["email"].toString().isEmpty()))
                    require((before["name"].toString().isEmpty() || person["name"] == before["name"]) &&
                                (before["email"].toString().isEmpty() || person["email"] == before["email"]),
                            "Keep existing recipients in order. Add new people at the end.");
                // Keep the individual draft, recipient override and send receipt.
                auto updated = before;
                updated.insert(person);
                people[i] = updated;
            }
            query("UPDATE interviews SET round=?, scheduled=CASE WHEN status='Scheduled' THEN ? ELSE scheduled END "
                  "WHERE id=?",
                  {round, when, id});
        }
        if (data.contains("minutes")) {
            const int minutes = data["minutes"].toInt();
            require(minutes > 0 && minutes <= 1440, "Choose a duration between 1 and 1440 minutes.");
            query("UPDATE interviews SET minutes=? WHERE id=?", {minutes, id});
        }
        if (data.contains("emailLink")) {
            const auto link = data["emailLink"].toString().trimmed();
            require(link.isEmpty() || !EventLinks::message(link).isEmpty(), "Paste a link to an open Gmail message.");
            content["emailLink"] = link;
        }
        content["people"] = people;
        content["notes"] = data["notes"].toString();
        savePrivate(id, content);
        if (state == "Completed") {
            // A panel may be filled in after Stop. Keep snoozes and completed recipients intact.
            for (int i = 1; i < people.size(); ++i)
                query("INSERT OR IGNORE INTO thank_yous(interview_id,recipient,due) "
                      "SELECT interview_id,?,due FROM thank_yous WHERE interview_id=? AND recipient=0",
                      {i, id});
        }
        // Logging historical meetings must never backfill reminders.
    });
    return id;
}

void TrackerStore::deleteMeeting(qint64 profile, qint64 app, qint64 meeting)
{
    transaction([&] {
        application(profile, app);
        one("SELECT id FROM interviews WHERE app_id=? AND id=?", {app, meeting});
        // Clean up legacy tables without foreign keys before removing the session links.
        const QString linked = "(SELECT session_id FROM interview_sessions WHERE interview_id=?)";
        query("DELETE FROM transcript_segments WHERE session_id IN " + linked, {meeting});
        query("DELETE FROM question_matches WHERE session_id IN " + linked, {meeting});
        query("DELETE FROM refinement_results WHERE session_id IN " + linked, {meeting});
        query("DELETE FROM conversation_sessions WHERE id IN " + linked, {meeting});
        query("DELETE FROM interviews WHERE id=?", {meeting});
    });
}

void TrackerStore::changeTask(qint64 profile, qint64 id, const QString &state, qint64 due)
{
    require(state == "Skipped" || state == "Sent elsewhere" || (state == "Pending" && due > 0), "Invalid reminder.");
    const auto changed =
        query("UPDATE thank_yous SET state=?,due=CASE WHEN ?>0 THEN ? ELSE due END WHERE id=? AND state='Pending' "
              "AND interview_id IN (SELECT i.id FROM interviews i JOIN applications a ON a.id=i.app_id "
              "WHERE a.profile_id=? AND i.status='Completed')",
              {state, due, due, id, profile})
            .numRowsAffected();
    require(changed == 1, "Reminder unavailable.");
}

void TrackerStore::changeDraft(qint64 profile, qint64 id, const QString &subject, const QString &body, const QString &to)
{
    auto row = one("SELECT t.interview_id,t.recipient FROM thank_yous t JOIN interviews i ON i.id=t.interview_id "
                   "JOIN applications a ON a.id=i.app_id WHERE t.id=? AND a.profile_id=? AND i.status='Completed' "
                   "AND t.state='Pending'",
                   {id, profile});
    auto meeting = row["interview_id"].toLongLong();
    auto content = privateData(meeting);
    auto people = content["people"].toList();
    if (people.isEmpty())
        people.append(QVariantMap{});
    const int index = row["recipient"].toInt();
    require(index >= 0 && index < people.size(), "Recipient unavailable.");
    auto person = people[index].toMap();
    person["subject"] = subject;
    person["body"] = body;
    if (!to.isNull())
        person["draftTo"] = to.trimmed();
    people[index] = person;
    content["people"] = people;
    savePrivate(meeting, content);
}

// The durable state is deliberately conservative. A crash after the request
// leaves "Check Gmail" in place, never an automatically retryable draft.
void TrackerStore::reserveMail(qint64 profile, qint64 app, const QVariantMap &review)
{
    transaction([&] {
        require(ThankYou::validate(review).isEmpty() && !review["attempt"].toString().isEmpty(),
                "Review the message again.");
        const auto id = review["id"].toLongLong();
        const auto row = one("SELECT t.interview_id,t.recipient FROM thank_yous t JOIN interviews i "
                             "ON t.interview_id=i.id JOIN applications a ON i.app_id=a.id "
                             "WHERE t.id=? AND a.profile_id=? AND i.app_id=? AND t.state='Pending' "
                             "AND i.status='Completed'", {id, profile, app});
        const auto meeting = row["interview_id"].toLongLong();
        const auto index = row["recipient"].toInt();
        auto data = privateData(meeting);
        auto people = data["people"].toList();
        auto person = people.value(index).toMap();
        require(person["draftTo"] == review["to"] && person["subject"] == review["subject"] &&
                person["body"] == review["body"], "The draft changed. Review it again.");
        auto others = query("SELECT recipient FROM thank_yous WHERE interview_id=? AND id<>? "
                            "AND state IN ('Sent via Gmail','Check Gmail','Sent elsewhere')", {meeting,id});
        while (others.next()) {
            const auto p = people.value(others.value(0).toInt()).toMap();
            const auto address = p.value("draftTo", p.value("email")).toString();
            require(address.compare(review["to"].toString(), Qt::CaseInsensitive) != 0,
                    "That address already has a sent or unconfirmed thank-you for this interview.");
        }
        person["sentFrom"] = review["from"];
        person["attempt"] = review["attempt"];
        person["attemptedAt"] = QDateTime::currentSecsSinceEpoch();
        people[index] = person;
        data["people"] = people;
        savePrivate(meeting, data);
        require(query("UPDATE thank_yous SET state='Check Gmail' WHERE id=? AND state='Pending'", {id})
                    .numRowsAffected() == 1, "This message is no longer pending.");
    });
}

void TrackerStore::finishMail(qint64 profile, qint64 id, const QString &attempt, const QString &gmailId)
{
    transaction([&] {
        const auto row = one("SELECT t.interview_id,t.recipient FROM thank_yous t JOIN interviews i "
                             "ON t.interview_id=i.id JOIN applications a ON i.app_id=a.id "
                             "WHERE t.id=? AND a.profile_id=? AND t.state='Check Gmail'", {id,profile});
        const auto meeting = row["interview_id"].toLongLong();
        const int index = row["recipient"].toInt();
        auto data = privateData(meeting);
        auto people = data["people"].toList();
        auto person = people.value(index).toMap();
        require(!attempt.isEmpty() && person["attempt"] == attempt, "This send is no longer current.");
        person.remove("attempt");
        if (!gmailId.isEmpty()) {
            person["gmailId"] = gmailId;
            person["sentAt"] = QDateTime::currentSecsSinceEpoch();
        }
        people[index] = person;
        data["people"] = people;
        savePrivate(meeting, data);
        query("UPDATE thank_yous SET state=? WHERE id=?", {gmailId.isEmpty() ? "Pending" : "Sent via Gmail", id});
    });
}

void TrackerStore::resolveMail(qint64 profile, qint64 app, qint64 id, bool wasSent)
{
    require(vault.unlocked(), "Unlock interview storage first.");
    require(query("UPDATE thank_yous SET state=? WHERE id=? AND state='Check Gmail' AND interview_id IN "
                  "(SELECT i.id FROM interviews i JOIN applications a ON a.id=i.app_id "
                  "WHERE a.profile_id=? AND i.app_id=? AND i.status='Completed')",
                  {wasSent ? "Sent via Gmail" : "Pending",id,profile,app}).numRowsAffected() == 1,
            "This thank-you is no longer waiting for confirmation.");
}

void TrackerStore::transition(qint64 id, const QString &state, qint64 ended)
{
    if (state == "Completed") {
        require(ended > 0 && ended <= QDateTime::currentSecsSinceEpoch(), "Check the actual end time.");
        query("UPDATE interviews SET status=?,ended=? WHERE id=?", {state, ended, id});
        schedule(id, ended);
    } else {
        require(state == "Canceled" || state == "No-show", "Invalid meeting status.");
        query("UPDATE interviews SET status=? WHERE id=?", {state, id});
        query("UPDATE thank_yous SET state='Skipped' WHERE interview_id=? AND state='Pending'", {id});
    }
}

void TrackerStore::setMeetingState(qint64 profile, qint64 app, qint64 id, const QString &state, qint64 ended)
{
    application(profile, app);
    const auto old = one("SELECT * FROM interviews WHERE id=? AND app_id=?", {id, app});
    require(old["status"] == "Scheduled" || old["status"] == "Live" ||
                (old["status"] == "Completed" && state == "Completed"),
            "Meeting unavailable.");
    require(state != "Completed" || old["started"].toLongLong() <= ended, "End time is before the call started.");
    transaction([&] { transition(id, state, ended); });
}

void TrackerStore::attach(qint64 profile, qint64 app, qint64 id, qint64 session)
{
    transaction([&] { attachSession(profile, app, id, session); });
}

TrackerStore::TranscriptSession TrackerStore::startTranscript(qint64 profile, qint64 job, qint64 app,
                                                               qint64 meeting, qint64 preparation, bool both, int days)
{
    require(vault.unlocked(), "Unlock interview storage to save a transcript.");
    require(!meeting || app, "Choose an interview in the current opportunity.");
    TranscriptSession result;
    // Commit the destination, session and transcript together. A failed start
    // must not leave an empty interview or reopen a completed call.
    transaction([&] {
        if (!profile) {
            require(!app && !preparation, "Choose the candidate for this interview.");
            QString name = "My interviews";
            for (int n = 2; query("SELECT id FROM candidate_profiles WHERE name=? COLLATE NOCASE", {name}).next(); ++n)
                name = QString("My interviews %1").arg(n);
            profile = db_.createProfile(name);
            require(profile, "Could not create a local interview profile.");
        }
        if (!app) {
            const QVariantMap destination = job ? QVariantMap{{"jobId", job}}
                                                : QVariantMap{{"company", "Unassigned calls"}};
            app = calendarApplication(profile, destination, "Interview");
            job = application(profile, app)["job_id"].toLongLong();
        }
        const auto target = application(profile, app);
        require(!target["archived"].toBool() && target["job_id"].toLongLong() == job,
                "Choose an active opportunity for this interview.");
        auto session = db_.startSession(preparation, true, false, profile, job);
        require(session, "Could not start an interview session.");
        meeting = attachSession(profile, app, meeting, session);
        TranscriptStore history(db_.sql(), vault);
        require(history.begin(session, both, days, QDateTime::currentSecsSinceEpoch()),
                "Could not start transcript storage. Check storage and try again.");
        result = {profile, job, session, meeting};
    });
    return result;
}

qint64 TrackerStore::attachSession(qint64 profile, qint64 app, qint64 id, qint64 session)
{
    const auto a = application(profile, app);
    const auto now = QDateTime::currentSecsSinceEpoch();
    one("SELECT id FROM conversation_sessions WHERE id=? AND kind='live' AND stopped_at IS NULL "
        "AND (owner_profile IS NULL OR owner_profile=?) AND (owner_job IS NULL OR owner_job=?)",
        {session, profile, a["job_id"]});
    if (!id) {
        id = query("INSERT INTO interviews(app_id,round,status,started,zone) VALUES(?,?,'Live',?,?)",
                   {app, a["round"], now, QString::fromUtf8(QTimeZone::systemTimeZoneId())})
                 .lastInsertId()
                 .toLongLong();
    } else {
        auto old = one("SELECT status FROM interviews WHERE id=? AND app_id=?", {id, app});
        require(old["status"] == "Scheduled" || old["status"] == "Completed" || old["status"] == "Live",
                "Cannot resume this meeting.");
        privateData(id);
        query("UPDATE interviews SET status='Live',started=coalesce(started,?),ended=NULL WHERE id=?", {now, id});
    }
    query("INSERT INTO interview_sessions(session_id,interview_id) VALUES(?,?)", {session, id});
    return id;
}

void TrackerStore::finish(qint64 session)
{
    auto q = query("SELECT interview_id FROM interview_sessions l JOIN interviews i ON i.id=l.interview_id "
                   "WHERE l.session_id=? AND i.status='Live'",
                   {session});
    if (!q.next())
        return;
    auto id = q.value(0).toLongLong();
    q.finish();
    transaction([&] { transition(id, "Completed", QDateTime::currentSecsSinceEpoch()); });
}

QVariantList TrackerStore::unassigned(qint64 profile, qint64 job) const
{
    return rows("SELECT s.id,s.started_at FROM conversation_sessions s LEFT JOIN call_notes n ON n.session_id=s.id "
                "LEFT JOIN interview_sessions l ON l.session_id=s.id WHERE coalesce(s.owner_profile,n.profile_id)=? "
                "AND coalesce(s.owner_job,n.job_id)=? "
                "AND s.stopped_at IS NOT NULL AND l.session_id IS NULL AND s.kind='live' ORDER BY s.id DESC",
                {profile, job});
}

void TrackerStore::linkExisting(qint64 profile, qint64 app, qint64 meeting, qint64 session)
{
    const auto job = application(profile, app)["job_id"];
    one("SELECT id FROM interviews WHERE app_id=? AND id=? AND status='Completed'", {app, meeting});
    require(query("INSERT INTO interview_sessions(session_id,interview_id) SELECT s.id,? FROM conversation_sessions s "
                  "LEFT JOIN call_notes n ON n.session_id=s.id WHERE s.id=? AND "
                  "coalesce(s.owner_profile,n.profile_id)=? AND coalesce(s.owner_job,n.job_id)=? "
                  "AND s.kind='live' AND s.stopped_at IS NOT NULL",
                  {meeting, session, profile, job})
                    .numRowsAffected() == 1,
            "The call cannot be linked to this role.");
}

QString TrackerStore::normalized(QString text)
{
    // Preserve signed amounts, decimals and units when comparing financial scenarios.
    static const QRegularExpression punctuation(R"([^\p{L}\p{N}%$€£+.-]+|[.-](?!\d|[$€£]))");
    return text.toCaseFolded().replace(QChar(0x2212), '-').replace(punctuation, " ").simplified();
}

bool TrackerStore::matches(const QuestionRecord &q, const QString &text)
{
    const auto needle = normalized(text);
    if (needle == normalized(q.canonical))
        return true;
    return std::any_of(q.variants.cbegin(), q.variants.cend(),
                       [&](const QString &v) { return normalized(v) == needle; });
}

QVariantList TrackerStore::suggestions(qint64 profile, qint64 app, const QString &round) const
{
    application(profile, app);
    return rows("SELECT * FROM anticipated_questions WHERE app_id=? AND round=? AND state='Suggested' ORDER BY id",
                {app, round});
}

void TrackerStore::suggest(qint64 profile, qint64 app, const QString &round, const QVariantList &items,
                           const QString &revision)
{
    require(application(profile, app)["round"] == round, "The round changed. Suggest questions again.");
    transaction([&] {
        int count = 0;
        for (const auto &value : items) {
            const auto row = value.toMap();
            const auto text = row["question"].toString().simplified(), reason = row["reason"].toString().simplified();
            if (normalized(text).size() < 8 || text.size() > 500 || reason.isEmpty() || reason.size() > 360)
                continue;
            count += query("INSERT INTO anticipated_questions(app_id,round,normalized,wording,reason,revision) "
                           "VALUES(?,?,?,?,?,?) ON CONFLICT(app_id,round,normalized) DO NOTHING",
                           {app, round, normalized(text), text, reason, revision})
                         .numRowsAffected();
            if (count >= 8)
                break;
        }
        require(count > 0, "No new distinct questions returned. Your saved work is unchanged.");
    });
}

qint64 TrackerStore::insertOpportunityQuestion(qint64 prep, const QString &text, QVector<QuestionRecord> &existing,
                                              bool reuseTrack)
{
    for (const auto &saved : std::as_const(existing)) {
        if (!matches(saved, text))
            continue;
        require(saved.tier == "talk_track", "Reword this question to distinguish it from the bank.");
        require(reuseTrack, "Already in Talk Track. Your saved answer is unchanged.");
        return saved.id;
    }
    QuestionRecord q;
    q.preparationId = prep;
    q.canonical = text;
    q.tier = "talk_track";
    q.intent = "opportunity";
    q.category = "opportunity";
    q.id = db_.upsertQuestion(q);
    require(q.id > 0, "Could not add a Talk Track question.");
    existing.append(q);
    return q.id;
}

void TrackerStore::addPracticeQuestion(qint64 profile, qint64 app, qint64 prep, const QString &question)
{
    const auto text = question.simplified();
    require(normalized(text).size() >= 8 && text.size() <= 500, "Enter a question of 8 to 500 characters.");
    transaction([&] {
        const auto a = application(profile, app);
        one("SELECT id FROM interview_preparations WHERE id=? AND profile_id=? AND application_id=? AND job_id=?",
            {prep, profile, app, a["job_id"]});
        auto existing = db_.questionsForPreparation(prep);
        insertOpportunityQuestion(prep, text, existing, false);
    });
}

void TrackerStore::review(qint64 profile, qint64 app, qint64 prep, const QVariantList &items, bool dismiss)
{
    auto a = application(profile, app);
    if (!dismiss)
        one("SELECT id FROM interview_preparations WHERE id=? AND profile_id=? AND application_id=? AND job_id=?",
            {prep, profile, app, a["job_id"]});
    transaction([&] {
        auto existing = db_.questionsForPreparation(prep);
        for (const auto &item : items) {
            const auto row = item.toMap();
            const auto source =
                one("SELECT * FROM anticipated_questions WHERE id=? AND app_id=? AND round=? AND state='Suggested'",
                    {row["id"], app, a["round"]});
            QVariant id;
            if (!dismiss) {
                auto text = row["wording"].toString().simplified();
                require(normalized(text).size() >= 4 && text.size() <= 500, "Enter a question before adding it.");
                id = insertOpportunityQuestion(prep, text, existing, true);
            }
            query("UPDATE anticipated_questions SET state=?,question_id=? WHERE id=?",
                  {dismiss ? "Dismissed" : "Added", id, source["id"]});
        }
    });
}
} // namespace ic

QHash<qint64, QVariantMap> ic::TrackerStore::questionSources(qint64 app) const
{
    QHash<qint64, QVariantMap> result;
    for (const auto &v : rows("SELECT question_id,reason,revision FROM anticipated_questions WHERE app_id=? AND "
                              "question_id IS NOT NULL ORDER BY id",
                              {app}))
        result.insert(v.toMap()["question_id"].toLongLong(), v.toMap());
    return result;
}

QStringList ic::TrackerStore::previousSuggestions(qint64 profile, qint64 app, const QString &round) const
{
    application(profile, app);
    auto q = query("SELECT wording FROM anticipated_questions WHERE app_id=? AND round=? ORDER BY id DESC LIMIT 40",
                   {app, round});
    QStringList out;
    while (q.next())
        out.append(q.value(0).toString());
    return out;
}
