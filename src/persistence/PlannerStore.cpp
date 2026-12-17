#include "persistence/TrackerStore.h"
#include "calendar/EventLinks.h"
#include <QJsonDocument>
#include <QSqlError>
#include <QUuid>

namespace ic
{
namespace
{
void check(bool ok, const QString &why)
{
    if (!ok)
        throw TrackerError{why};
}
QByteArray purpose(qint64 profile, qint64 id)
{
    return "planner/" + QByteArray::number(profile) + "/" + QByteArray::number(id);
}
QString folded(QString s) { return s.simplified().toCaseFolded(); }
} // namespace

bool TrackerStore::migratePlanner(QSqlDatabase db, QString &error)
{
    const QStringList steps{
        "ALTER TABLE interviews ADD COLUMN minutes INTEGER NOT NULL DEFAULT 45",
        "CREATE TABLE planner_items(id INTEGER PRIMARY KEY AUTOINCREMENT, "
        "profile_id INTEGER NOT NULL REFERENCES candidate_profiles(id) ON DELETE CASCADE, "
        "app_id INTEGER REFERENCES applications(id) ON DELETE SET NULL, kind TEXT NOT NULL, "
        "at INTEGER NOT NULL, minutes INTEGER NOT NULL, done INTEGER NOT NULL DEFAULT 0, payload BLOB NOT NULL)",
        "CREATE INDEX planner_by_profile ON planner_items(profile_id,at)",
        "CREATE TABLE calendar_posts(interview_id INTEGER UNIQUE REFERENCES interviews(id) ON DELETE CASCADE, "
        "item_id INTEGER UNIQUE REFERENCES planner_items(id) ON DELETE CASCADE, "
        "payload BLOB NOT NULL, sent INTEGER NOT NULL DEFAULT 0, CHECK((interview_id IS NULL) != (item_id IS NULL)))",
        "INSERT INTO schema_migrations(version,applied_at) VALUES(8,datetime('now'))"};
    if (!db.transaction()) {
        error = db.lastError().text();
        return false;
    }
    QSqlQuery q(db);
    for (const auto &step : steps) {
        if (!q.exec(step)) {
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

// Runs inside the save transaction so an invalid time, duplicate link or failed
// encryption cannot leave an empty opportunity in the library.
qint64 TrackerStore::calendarApplication(qint64 profile, const QVariantMap &firm, const QString &round)
{
    const auto name = firm["company"].toString().simplified(), role = firm["title"].toString().simplified();
    qint64 job = firm["jobId"].toLongLong();
    if (job) {
        one("SELECT id FROM job_profiles WHERE id=?", {job});
    } else {
        check(!name.isEmpty() && name.size() <= 160 && role.size() <= 160, "Enter the firm name.");
        for (const auto &v : db_.jobs()) {
            const auto existing = v.toMap();
            if (folded(existing["company"].toString()) != folded(name) ||
                (!role.isEmpty() && folded(existing["title"].toString()) != folded(role)))
                continue;
            check(!job, "Choose which saved role at this firm to use.");
            job = existing["id"].toLongLong();
        }
        if (!job)
            job = db_.insertJob({}, name, role, {}, {}, {}, {}, {});
        check(job, "Could not save the new opportunity.");
    }
    auto existing = rows("SELECT id FROM applications WHERE profile_id=? AND job_id=? AND archived=0",
                         {profile, job});
    check(existing.size() <= 1, "Choose the correct application cycle.");
    if (!existing.isEmpty())
        return existing.first().toMap()["id"].toLongLong();
    const auto id = trackJob(profile, job);
    if (!round.isEmpty())
        update(profile, id, "Interviewing", round, false);
    return id;
}

QVariantList TrackerStore::plannerItems(qint64 profile) const
{
    auto items = rows("SELECT -p.id AS id,p.app_id,p.kind,p.at,p.minutes,p.payload,j.company, "
                      "CASE p.done WHEN 1 THEN 'Completed' ELSE 'Scheduled' END AS status, "
                      "coalesce(c.sent,0) AS linked,c.sent=0 AS pendingPost "
                      "FROM planner_items p LEFT JOIN applications a ON a.id=p.app_id AND a.profile_id=p.profile_id "
                      "LEFT JOIN job_profiles j ON j.id=a.job_id LEFT JOIN calendar_posts c ON c.item_id=p.id "
                      "WHERE p.profile_id=? ORDER BY p.at,p.id", {profile});
    for (auto &v : items) {
        auto entry = v.toMap();
        const auto payload = entry.take("payload").toByteArray();
        const auto doc = vault.unlocked() ? QJsonDocument::fromJson(vault.read(
            payload, purpose(profile, entry["id"].toLongLong()))) : QJsonDocument();
        entry["locked"] = !doc.isObject();
        entry["title"] = doc.isObject() ? doc.object()["title"].toString() : QString("Private event");
        entry["notes"] = doc.object()["notes"].toString();
        entry["emailLink"] = doc.object()["emailLink"].toString();
        v = entry;
    }
    return items;
}

qint64 TrackerStore::saveItem(qint64 profile, const QVariantMap &data)
{
    auto key = data["id"].toLongLong();
    const auto at = data["when"].toLongLong();
    const auto minutes = data["minutes"].toInt();
    const auto kind = data["kind"].toString(), title = data["title"].toString().simplified();
    check(key <= 0 && profile && (kind == "Networking" || kind == "Reminder" || kind == "Personal"),
          "Choose an event type.");
    check(!title.isEmpty() && title.size() <= 160 && at > 0 && minutes >= 1 && minutes <= 1440,
          "Enter a title, date, time and duration.");
    check(vault.unlocked(), "Unlock storage to save this event.");
    transaction([&] {
        qint64 app = 0;
        QJsonObject content;
        if (key) {
            const auto old = one("SELECT payload FROM planner_items WHERE id=? AND profile_id=?", {-key, profile});
            content = QJsonDocument::fromJson(vault.read(old["payload"].toByteArray(), purpose(profile, key))).object();
            check(!content.isEmpty(), "Could not open this item for editing.");
        }
        if (kind == "Networking") {
            app = data["applicationId"].toLongLong();
            if (app)
                check(!application(profile, app)["archived"].toBool(), "Choose an active opportunity.");
            else if (!data["firm"].toMap().isEmpty())
                app = calendarApplication(profile, data["firm"].toMap(), {});
        }
        if (!key)
            key = -query("INSERT INTO planner_items(profile_id,kind,at,minutes,payload) VALUES(?,?,?,?,X'')",
                         {profile, kind, at, minutes}).lastInsertId().toLongLong();
        if (data.contains("emailLink")) {
            const auto link = data["emailLink"].toString().trimmed();
            check(link.isEmpty() || !EventLinks::message(link).isEmpty(), "Paste a link to an open Gmail message.");
            content["emailLink"] = link;
        }
        content["title"] = title;
        content["notes"] = data["notes"].toString();
        const auto body = QJsonDocument(content).toJson(QJsonDocument::Compact);
        const auto sealed = vault.seal(body, purpose(profile, key));
        check(!sealed.isEmpty(), "Could not encrypt this event.");
        query("UPDATE planner_items SET app_id=?,kind=?,at=?,minutes=?,payload=? WHERE id=? AND profile_id=?",
              {app ? QVariant(app) : QVariant(), kind, at, minutes, sealed, -key, profile});
    });
    return key;
}
void TrackerStore::removeItem(qint64 profile, qint64 key)
{
    check(key < 0 && query("DELETE FROM planner_items WHERE profile_id=? AND id=?", {profile,-key})
                         .numRowsAffected() == 1, "This event is no longer available.");
}
void TrackerStore::completeItem(qint64 profile, qint64 key, bool done)
{
    check(key < 0 && query("UPDATE planner_items SET done=? WHERE profile_id=? AND id=?", {int(done),profile,-key})
                         .numRowsAffected() == 1, "This event is no longer available.");
}

// Reserve a stable Google ID *before* the POST. A retry after a timeout, crash
// or cancelled live-session transition must not create a second Google event.
QVariantMap TrackerStore::eventReference(qint64 profile, qint64 key) const
{
    check(vault.unlocked() && key && profile, "Unlock storage to open this event.");
    if (key > 0) {
        const auto row = one("SELECT c.payload FROM calendar_links c JOIN interviews i ON i.id=c.interview_id "
                             "JOIN applications a ON a.id=i.app_id WHERE c.profile_id=? AND a.profile_id=? AND i.id=?",
                             {profile, profile, key});
        return calendarLink(profile, key, row["payload"].toByteArray());
    }
    const auto row = one("SELECT c.payload FROM calendar_posts c JOIN planner_items p ON p.id=c.item_id "
                         "WHERE p.profile_id=? AND p.id=? AND c.sent=1", {profile, -key});
    const auto json = QJsonDocument::fromJson(vault.read(row["payload"].toByteArray(), "post/" + purpose(profile, key)));
    check(json.isObject(), "Could not verify the Google Calendar reference.");
    return json.toVariant().toMap();
}

QVariantMap TrackerStore::preparePost(qint64 profile, qint64 key, const QString &subject)
{
    QVariantMap draft;
    transaction([&] { draft = postDraft(profile, key, subject, true); });
    return draft;
}
QVariantMap TrackerStore::postDraft(qint64 profile, qint64 key, const QString &subject, bool reserve)
{
    check(vault.unlocked() && key && !subject.isEmpty(), "Unlock storage and connect Google Calendar first.");
    QVariantMap entry;
    for (const auto &v : schedule(profile)) {
        if (v.toMap()["id"] == key) {
            entry = v.toMap();
            break;
        }
    }
    check(!entry.isEmpty() && !entry["linked"].toBool() && !entry["locked"].toBool() &&
          !entry["archived"].toBool() && entry["status"] == "Scheduled", "Choose an unlinked scheduled event.");
    auto title = entry["title"].toString();
    if (key > 0) {
        const auto company = entry["company"].toString();
        title = (company.isEmpty() ? title : company) + " · " + entry["round"].toString();
    }
    const auto at = entry["at"].toLongLong();
    const auto tag = "post/" + purpose(profile, key);
    const auto clause = key > 0 ? "interview_id=?" : "item_id=?";
    const auto previous = rows(QString("SELECT payload FROM calendar_posts WHERE ") + clause, {qAbs(key)});
    QString id;
    if (!previous.isEmpty()) {
        auto bytes = previous.first().toMap()["payload"].toByteArray();
        auto saved = QJsonDocument::fromJson(vault.read(bytes, tag)).object();
        check(saved["subject"] == subject && !saved["id"].toString().isEmpty(),
              "Retry with the original Google account.");
        id = saved["id"].toString();
    } else {
        check(reserve, "The pending Google request is no longer available.");
        id = QUuid::createUuid().toString(QUuid::Id128);
        auto sealed = vault.seal(QJsonDocument(QJsonObject{{"subject", subject}, {"id", id}})
                                     .toJson(QJsonDocument::Compact), tag);
        check(!sealed.isEmpty(), "Could not secure the Google event reference.");
        query("INSERT INTO calendar_posts(interview_id,item_id,payload) VALUES(?,?,?)",
              {key > 0 ? QVariant(key) : QVariant(), key < 0 ? QVariant(-key) : QVariant(), sealed});
    }
    return {{"id",id}, {"subject",subject}, {"title",title.simplified().left(260)}, {"start",at},
            {"end",at + 60*entry["minutes"].toInt()}, {"reminder",entry["kind"]=="Reminder"},
            {"app",entry["app_id"]}, {"round",entry["round"]}};
}
void TrackerStore::confirmPost(qint64 profile, qint64 key, const QString &subject, const QVariantMap &event)
{
    const auto draft = postDraft(profile, key, subject, false);
    check(draft["id"] == event["id"] && draft["start"] == event["start"] && draft["end"] == event["end"] &&
          draft["title"] == event["title"] && !event["cancelled"].toBool(), "Event changed. Check Google Calendar.");
    if (key > 0)
        linkCalendar(profile, draft["app"].toLongLong(), key, subject, event, draft["round"].toString(), {});
    else
        query("UPDATE calendar_posts SET sent=1 WHERE item_id=?", {-key});
}
} // namespace ic
