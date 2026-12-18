#include "calendar/CalendarClient.h"
#include "persistence/TrackerStore.h"
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QSqlError>
#include <QTimeZone>
#include <QUuid>

namespace ic
{
namespace
{
void ensure(bool ok, const QString &message = "This Calendar link is unavailable for the selected profile.")
{
    if (!ok)
        throw TrackerError{message};
}
QByteArray purpose(qint64 profile, qint64 meeting)
{
    return "calendar/" + QByteArray::number(profile) + "/" + QByteArray::number(meeting);
}
QString nonce()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}
void validateCalendarSlot(const QString &slot)
{
    const auto prefix = QStringLiteral("google-calendar-");
    ensure(slot.startsWith(prefix) && !QUuid(slot.mid(prefix.size())).isNull());
}
QByteArray fingerprint(const QString &subject, const QString &id)
{
    return QCryptographicHash::hash((subject + "/primary/" + id).toUtf8(), QCryptographicHash::Sha256);
}
} // namespace
bool TrackerStore::migrateCalendar(QSqlDatabase db, QString &error)
{
    if (!db.transaction())
    {
        error = db.lastError().text();
        return false;
    }
    const QStringList statements{
        "CREATE TABLE calendar_connections(profile_id INTEGER PRIMARY KEY REFERENCES candidate_profiles(id) ON "
        "DELETE CASCADE, slot TEXT NOT NULL UNIQUE)",
        "CREATE TABLE calendar_links(interview_id INTEGER PRIMARY KEY REFERENCES interviews(id) ON DELETE CASCADE,"
        "profile_id INTEGER NOT NULL REFERENCES candidate_profiles(id) ON DELETE CASCADE, "
        "event_key BLOB NOT NULL, occurrence_key BLOB, payload BLOB NOT NULL, UNIQUE(profile_id,event_key), "
        "UNIQUE(profile_id,occurrence_key))",
        "INSERT INTO schema_migrations(version,applied_at) VALUES(7,datetime('now'))"};
    QSqlQuery q(db);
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
bool TrackerStore::migrateGoogleAccounts(QSqlDatabase db, QString &error)
{
    // The existing table still identifies the active account. Copy only opaque
    // keyring references, so upgrades never need to read or rewrite credentials.
    if (!db.transaction()) {
        error = db.lastError().text();
        return false;
    }
    QSqlQuery q(db);
    if (q.exec("CREATE TABLE google_accounts(slot TEXT PRIMARY KEY NOT NULL, profile_id INTEGER NOT NULL "
               "REFERENCES candidate_profiles(id) ON DELETE CASCADE)") &&
        q.exec("INSERT INTO google_accounts(profile_id,slot) SELECT profile_id,slot FROM calendar_connections") &&
        q.exec("INSERT INTO schema_migrations(version,applied_at) VALUES(9,datetime('now'))") && db.commit())
        return true;
    error = q.lastError().isValid() ? q.lastError().text() : db.lastError().text();
    db.rollback();
    return false;
}
QString TrackerStore::calendarSlot(qint64 profile) const
{
    auto q = query("SELECT slot FROM calendar_connections WHERE profile_id=?", {profile});
    if (!q.next())
        return {};
    auto id = q.value(0).toString();
    validateCalendarSlot(id);
    return id;
}
QStringList TrackerStore::calendarSlots(qint64 profile) const
{
    auto q = query("SELECT slot FROM google_accounts WHERE profile_id=? ORDER BY rowid", {profile});
    QStringList result;
    while (q.next()) {
        const auto slot = q.value(0).toString();
        validateCalendarSlot(slot);
        result.append(slot);
    }
    return result;
}
void TrackerStore::addCalendarSlot(qint64 profile, const QString &slot)
{
    validateCalendarSlot(slot);
    transaction([&] {
        query("INSERT INTO google_accounts(profile_id,slot) VALUES(?,?)", {profile, slot});
        selectCalendarSlot(profile, slot);
    });
}
void TrackerStore::selectCalendarSlot(qint64 profile, const QString &slot)
{
    // No explicit override means use the signed-in Superday account.
    if (slot.isEmpty()) {
        query("DELETE FROM calendar_connections WHERE profile_id=?", {profile});
        return;
    }
    ensure(query("INSERT INTO calendar_connections(profile_id,slot) SELECT profile_id,slot FROM google_accounts "
                 "WHERE profile_id=? AND slot=? ON CONFLICT(profile_id) DO UPDATE SET slot=excluded.slot",
                 {profile, slot}).numRowsAffected() == 1, "This Google account is unavailable for this profile.");
}
void TrackerStore::removeCalendarSlot(qint64 profile, const QString &slot)
{
    transaction([&] {
        query("DELETE FROM calendar_connections WHERE profile_id=? AND slot=?", {profile, slot});
        ensure(query("DELETE FROM google_accounts WHERE profile_id=? AND slot=?", {profile, slot}).numRowsAffected() == 1);
    });
}
QVariantMap TrackerStore::calendarLink(qint64 profile, qint64 meeting, const QByteArray &payload) const
{
    auto data = QJsonDocument::fromJson(vault.read(payload, purpose(profile, meeting)));
    ensure(data.isObject(), "Could not verify this Calendar link. Check interview storage.");
    return data.toVariant().toMap();
}
QByteArray TrackerStore::sealCalendar(qint64 profile, qint64 meeting, const QVariantMap &data) const
{
    auto payload =
        vault.seal(QJsonDocument::fromVariant(data).toJson(QJsonDocument::Compact), purpose(profile, meeting));
    ensure(!payload.isEmpty(), "Unlock interview storage before linking Calendar.");
    return payload;
}
QVariantList TrackerStore::calendarLinks(qint64 profile, bool scheduledOnly) const
{
    auto q = query("SELECT i.id,c.payload FROM calendar_links c JOIN interviews i ON i.id=c.interview_id "
                   "JOIN applications a ON a.id=i.app_id WHERE a.profile_id=? AND c.profile_id=? AND (?=0 OR "
                   "i.status='Scheduled') ORDER BY i.scheduled",
                   {profile, profile, int(scheduledOnly)});
    QVariantList result;
    while (q.next())
    {
        auto meeting = q.value(0).toLongLong();
        auto data = calendarLink(profile, meeting, q.value(1).toByteArray());
        data["meeting"] = meeting;
        result.append(data);
    }
    return result;
}
qint64 TrackerStore::linkCalendar(qint64 profile, qint64 app, qint64 meeting, const QString &subject,
                                  const QVariantMap &event, const QString &round, const QVariantList &contacts,
                                  const QVariantMap &firm)
{
    ensure(vault.unlocked(), "Unlock interview storage in Privacy first.");
    if (app || meeting)
        ensure(!application(profile, app)["archived"].toBool(), "Choose an active application.");
    ensure(!subject.isEmpty() && !event["cancelled"].toBool() &&
               CalendarClient::sameOccurrence(event, event) && !round.trimmed().isEmpty(),
           "Choose an active application, round and confirmed event.");
    auto start = event["start"].toLongLong(), end = event["end"].toLongLong(),
         now = QDateTime::currentSecsSinceEpoch();
    ensure(start > 0 && end > start);
    const auto key = fingerprint(subject, event["id"].toString());
    QVariant occurrence;
    if (!event["series"].toString().isEmpty())
    {
        ensure(event["original"].toLongLong() > 0);
        occurrence = fingerprint(subject, event["series"].toString() + "/" + event["original"].toString());
    }
    transaction(
        [&]
        {
            auto dupe = query(
                "SELECT interview_id FROM calendar_links WHERE profile_id=? AND (event_key=? OR occurrence_key=?)",
                {profile, key, occurrence});
            ensure(!dupe.next(), "This event is already linked to an interview in this profile.");
            if (!app)
                app = calendarApplication(profile, firm, round);
            if (meeting)
            {
                auto existing = one("SELECT status FROM interviews WHERE id=? AND app_id=? AND NOT EXISTS "
                                    "(SELECT 1 FROM calendar_links WHERE interview_id=interviews.id)",
                                    {meeting, app});
                ensure(existing["status"] == "Scheduled" || existing["status"] == "Completed");
                if (existing["status"] == "Scheduled")
                    query("UPDATE interviews SET scheduled=? WHERE id=?", {start, meeting});
                else
                    ensure(contacts.isEmpty(), "Past interview contacts stay as recorded.");
            }
            else
            {
                const bool past = end <= now;
                meeting =
                    query("INSERT INTO interviews(app_id,round,status,scheduled,ended,zone) VALUES(?,?,?,?,?,?)",
                          {app, round.trimmed(), past ? "Completed" : "Scheduled", start,
                           past ? QVariant(end) : QVariant(), QString::fromUtf8(QTimeZone::systemTimeZoneId())})
                        .lastInsertId()
                        .toLongLong();
            }
            query("UPDATE interviews SET minutes=? WHERE id=?", {qBound(1LL, (end - start) / 60, 1440LL), meeting});
            query("DELETE FROM calendar_posts WHERE interview_id=?", {meeting});
            if (!contacts.isEmpty())
            {
                auto data = privateData(meeting);
                auto people = data["people"].toList();
                QSet<QString> seen;
                for (const auto &v : people)
                    seen.insert(v.toMap()["email"].toString().toCaseFolded());
                const auto options = event["people"].toList();
                for (const auto &index : contacts)
                {
                    bool ok = false;
                    auto person = options.value(index.toInt(&ok)).toMap();
                    auto addr = person["email"].toString().toCaseFolded();
                    ensure(ok && !addr.isEmpty(), "Confirm the interviewer selection.");
                    if (!seen.contains(addr))
                    {
                        people.append(person);
                        seen.insert(addr);
                    }
                }
                data["people"] = people;
                savePrivate(meeting, data);
            }
            const QVariantMap link{{"calendar", "primary"},
                                   {"subject", subject},
                                   {"id", event["id"]},
                                   {"series", event["series"]},
                                   {"original", event["original"]},
                                   {"start", start},
                                   {"end", end},
                                   {"checked", now},
                                   {"cancelled", false},
                                   {"revision", nonce()}};
            query("INSERT INTO calendar_links(interview_id,profile_id,event_key,occurrence_key,payload) "
                  "VALUES(?,?,?,?,?)",
                  {meeting, profile, key, occurrence, sealCalendar(profile, meeting, link)});
        });
    return meeting;
}
void TrackerStore::calendarCheck(qint64 profile, const QString &subject, const QVariantMap &expected,
                                 const QVariantMap &event)
{
    const auto meeting = expected["meeting"].toLongLong();
    transaction(
        [&]
        {
            const auto row = one("SELECT payload FROM calendar_links c JOIN interviews i ON i.id=c.interview_id "
                                 "JOIN applications a ON i.app_id=a.id "
                                 "WHERE c.profile_id=? AND a.profile_id=? AND i.id=? AND i.status='Scheduled'",
                                 {profile, profile, meeting});
            auto link = calendarLink(profile, meeting, row["payload"].toByteArray());
            ensure(!subject.isEmpty() && link["subject"] == subject && expected["revision"] == link["revision"] &&
                   CalendarClient::sameOccurrence(link, event));
            if (!event["cancelled"].toBool())
            {
                ensure(event["start"].toLongLong() > 0 && event["end"].toLongLong() > event["start"].toLongLong());
                link["start"] = event["start"];
                link["end"] = event["end"];
            }
            link["cancelled"] = event["cancelled"].toBool();
            link["checked"] = QDateTime::currentSecsSinceEpoch();
            link["revision"] = nonce();
            query("UPDATE calendar_links SET payload=? WHERE interview_id=?",
                  {sealCalendar(profile, meeting, link), meeting});
        });
}
void TrackerStore::resolveCalendar(qint64 profile, qint64 app, qint64 meeting, const QString &subject,
                                   const QString &action, const QString &revision)
{
    application(profile, app);
    transaction(
        [&]
        {
            auto row =
                one("SELECT i.status,c.payload FROM interviews i JOIN calendar_links c ON c.interview_id=i.id "
                    "WHERE i.id=? AND i.app_id=? AND c.profile_id=?",
                    {meeting, app, profile});
            auto link = calendarLink(profile, meeting, row["payload"].toByteArray());
            ensure(link["revision"] == revision, "Calendar changed. Review the updated interview.");
            if (action == "unlink")
            {
                query("DELETE FROM calendar_links WHERE interview_id=?", {meeting});
                return;
            }
            ensure(row["status"] == "Scheduled" && link["subject"] == subject && !subject.isEmpty(),
                   "Check Google account and interview status.");
            if (action == "cancel" && link["cancelled"].toBool())
                transition(meeting, "Canceled", 0);
            else if (action == "move" && !link["cancelled"].toBool())
                query("UPDATE interviews SET scheduled=? WHERE id=?", {link["start"], meeting});
            else
                throw TrackerError{"Check the latest Calendar change first."};
        });
}
} // namespace ic
