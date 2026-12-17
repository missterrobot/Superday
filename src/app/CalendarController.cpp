#include "app/CalendarController.h"
#include "app/Backend.h"
#include "calendar/EventLinks.h"
#include "calendar/ThankYou.h"
#include "platform/common/InterviewKey.h"
#include <QDesktopServices>
#include <QFile>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QUuid>
namespace ic
{
CalendarController::CalendarController(Backend *owner) : QObject(owner), b(owner) {}
TrackerStore &CalendarController::store()
{
    return b->tracker_.store_;
}
void CalendarController::initialize()
{
    connect(&b->tracker_, &OpportunityTracker::changed, this, &CalendarController::workspace);
    connect(&client_, &CalendarClient::browserRequested, this,
            [this](const QUrl &url)
            {
                if (!QDesktopServices::openUrl(url))
                {
                    client_.cancel();
                    setState("Could not open Google in the system browser.");
                }
            });
    connect(&client_, &CalendarClient::failed, this,
            [this](const QString &s, bool reconnect)
            {
                reconnect_ |= reconnect;
                if (operation_ == "source" || operation_ == "launch")
                {
                    source_["error"] = s;
                    sourceRef_.clear();
                    if (operation_ == "launch")
                        b->setStatus(s);
                }
                // Only preflight failures use this signal. Once submitted, mailResult
                // distinguishes a definitive rejection from an uncertain outcome.
                if (sending_)
                {
                    completeMail({}, false, s);
                    return;
                }
                if (posting_)
                {
                    posting_ = 0;
                    setState("Saved locally. " + s);
                    b->setStatus(status_);
                    return;
                }
                setState(s);
            });
    connect(&client_, &CalendarClient::authenticated, this,
            [this](const QJsonObject &account)
            {
                saveAccount(account);
                if (operation_ == "login")
                {
                    setState(canSend() ? "Gmail sending enabled. Review each message before sending."
                             : canCreate() ? "Connected. You can now add events to your primary calendar."
                                         : "Connected. You can now choose an interview from your primary calendar.");
                    autoCheck_ = true;
                    workspace();
                }
            });
    connect(&client_, &CalendarClient::mailResult, this, &CalendarController::completeMail);
    connect(&client_, &CalendarClient::created, this, [this](const QVariantMap &event) {
        const auto key = posting_;
        posting_ = 0;
        if (!key || !usable())
            return;
        try {
            store().confirmPost(profile_, key, client_.subject(), event);
            setState("Added to your primary Google Calendar.");
        } catch (const TrackerError &) {
            setState("Created on Google. Could not confirm the local link. Check the event before retrying.");
        }
        b->tracker_.refresh();
        b->setStatus(status_);
    });
    connect(&client_, &CalendarClient::listed, this,
            [this](const QVariantList &events)
            {
                events_ = events;
                emit resultsChanged();
                setState(events.isEmpty() ? "No timed events in this window."
                         : events.size() == 1
                             ? "1 timed event on your primary calendar."
                             : QString("%1 timed events on your primary calendar.").arg(events.size()));
            });
    connect(&client_, &CalendarClient::selected, this,
            [this](const QVariantMap &e)
            {
                selection_ = e;
                events_.clear();
                emit resultsChanged();
                setState("Check the date and select only the interviewers you want to save.");
            });
    connect(&client_, &CalendarClient::sourceReady, this, [this](QVariantMap web) {
        const auto key = source_.value("key").toLongLong();
        const bool launch = operation_ == "launch";
        if (!key || (!launch && operation_ != "source"))
            return;
        try {
            // A link can be removed or replaced while Google is responding.
            const auto current = store().eventReference(profile_, key);
            if (!usable() || current["subject"] != client_.subject()
                || !CalendarClient::sameOccurrence(sourceRef_, current))
                throw TrackerError{"Reopen this event to check the current link."};
            web["key"] = key;
            if (web["calendar"].toUrl().isEmpty())
                web["error"] = "Google did not provide a Calendar link.";
            source_ = web;
        } catch (const TrackerError &e) {
            source_ = {{"key",key}, {"error",e.message}};
        }
        sourceRef_.clear();
        const auto issue = source_.value("error").toString();
        if (launch) {
            if (issue.isEmpty())
                openCalendar(source_["calendar"].toString());
            source_.clear();
        }
        if (launch && !issue.isEmpty())
            b->setStatus(issue);
        setState(issue);
    });
    connect(&client_, &CalendarClient::revoked, this,
            [this]
            {
                operation_.clear();
                disconnectCalendar(false);
            });
    connect(&client_, &CalendarClient::checked, this,
            [this](const QVariantMap &link, const QVariantMap &event)
            {
                try
                {
                    store().calendarCheck(profile_, client_.subject(), link, event);
                }
                catch (const TrackerError &)
                {
                    ++skipped_;
                }
            });
    connect(&client_, &CalendarClient::refreshed, this,
            [this](int ok, int missing)
            {
                const int checked = ok - skipped_;
                QString result = checked == 1 ? "Checked 1 scheduled interview."
                                              : QString("Checked %1 scheduled interviews.").arg(checked);
                if (missing + skipped_)
                    result +=
                        QString(" Could not verify %1. Local schedules are unchanged.").arg(missing + skipped_);
                setState(result);
                b->tracker_.refresh();
            });
    workspace();
}
void CalendarController::setState(const QString &message, const QString &activity)
{
    operation_ = activity;
    status_ = message;
    emit changed();
}
void CalendarController::clearResults()
{
    source_.clear();
    sourceRef_.clear();
    events_.clear();
    selection_.clear();
    emit resultsChanged();
}
void CalendarController::cancel()
{
    ++serial_;
    discardMailReview();
    const auto interrupted = sending_;
    sending_ = 0;
    attempt_.clear();
    if (posting_)
        b->setStatus("Saved locally. Google confirmation interrupted. Check Calendar before retrying.");
    posting_ = 0;
    client_.cancel();
    clearResults();
    setState({});
    if (interrupted)
    {
        const QString message = "Send interrupted. Check Gmail Sent before trying again.";
        b->setStatus(message);
        emit mailFinished(interrupted, message, false, true);
    }
}
void CalendarController::beforeLive()
{
    if (busy() || !review_.isEmpty() || !events_.isEmpty() || !selection_.isEmpty() || !source_.isEmpty())
        cancel();
}
bool CalendarController::usable() const
{
    return profile_ && profile_ == b->profileId_ && app_ == b->tracker_.app_ && !b->sessionOpen();
}
void CalendarController::workspace()
{
    if (b->sessionOpen())
        return;
    const auto profile = b->profileId_, app = b->tracker_.app_;
    if (profile_ != profile || (app_ != app && !posting_))
        cancel();
    app_ = app;
    if (profile_ != profile)
    {
        profile_ = profile;
        client_.restore({});
        credentials_ = {};
        slot_.clear();
        reconnect_ = false;
        warning_.clear();
        autoCheck_ = false;
        if (profile)
        {
            try
            {
                slot_ = store().calendarSlot(profile);
                if (!slot_.isEmpty())
                {
                    auto saved = QJsonDocument::fromJson(readInterviewKey(slot_)).object();
                    if (saved.value("profile").toString() == QString::number(profile))
                    {
                        credentials_ = saved;
                        client_.restore(saved);
                    }
                    if (!client_.connected())
                        warning_ = "Could not unlock the saved Google connection. Unlock your keyring and reopen "
                                   "Superday, or disconnect locally.";
                    else
                        autoCheck_ = true;
                }
            }
            catch (const TrackerError &)
            {
                warning_ = "Calendar storage is unavailable.";
            }
        }
        emit changed();
    }
    if (autoCheck_ && store().vault.unlocked() && !busy() && client_.connected())
    {
        autoCheck_ = false;
        QTimer::singleShot(0, this,
                           [this, profile]
                           {
                               if (usable() && profile == profile_ && !busy() && review_.isEmpty() && selection_.isEmpty() &&
                                   events_.isEmpty())
                                   refresh();
                           });
    }
}
void CalendarController::saveAccount(const QJsonObject &account)
{
    credentials_ = account;
    credentials_["profile"] = QString::number(profile_);
    reconnect_ = false;
    warning_.clear();
    const bool firstConnection = slot_.isEmpty();
    try
    {
        slot_ = store().calendarSlot(profile_, true);
        if (storeInterviewKey(slot_, QJsonDocument(credentials_).toJson(QJsonDocument::Compact)))
            return;
        if (firstConnection)
        {
            // Keep only the controller's session copy. Don't leave a broken connection on restart.
            removeInterviewKey(slot_);
            store().removeCalendarSlot(profile_);
            slot_.clear();
        }
    }
    catch (const TrackerError &)
    {
    }
    warning_ = "Google sign-in could not be saved to the system keyring. Reconnect after closing Superday.";
}
bool CalendarController::forgetProfile(qint64 profile)
{
    try
    {
        const auto id = store().calendarSlot(profile);
        if (!id.isEmpty() && !removeInterviewKey(id))
        {
            setState("The system keyring could not remove this Google connection. Unlock it and try again.");
            return false;
        }
        store().removeCalendarSlot(profile);
    }
    catch (const TrackerError &e)
    {
        setState(e.message);
        return false;
    }
    if (profile == profile_)
    {
        cancel();
        client_.restore({});
        credentials_ = {};
        slot_.clear();
        warning_.clear();
        reconnect_ = autoCheck_ = false;
        setState("Disconnected. Interview details are still saved locally.");
    }
    return true;
}
void CalendarController::disconnectCalendar(bool revoke)
{
    if (busy() || !usable())
        return;
    clearResults();
    if (!revoke)
    {
        forgetProfile(profile_);
        return;
    }
    setState("Revoking Google access…", "revoke");
    client_.revoke();
}
void CalendarController::signIn(bool write, bool gmail)
{
    if (!usable() || busy())
        return;
    discardMailReview();
    clearResults();
    if (client_.connected())
    {
        setState("Complete sign-in in your browser.", "login");
        client_.authorize(credentials_, write, gmail);
        return;
    }
    if (saved())
    {
        setState("Unlock or disconnect the previous Google account first.");
        return;
    }
    const int serial = ++serial_;
    setState("Select the Google Desktop app JSON file.", "picker");
    pickLocalFiles(this,
                   {"Choose Google desktop client",
                    QStandardPaths::writableLocation(QStandardPaths::DownloadLocation),
                    "Google desktop client",
                    {"*.json"}},
                   [this, serial, write, gmail](const QList<QUrl> &urls, const QString &error)
                   {
                       if (serial != serial_ || !usable())
                           return;
                       if (urls.isEmpty())
                       {
                           setState(error);
                           return;
                       }
                       QFile file(urls.first().toLocalFile());
                       if (!file.open(QFile::ReadOnly) || file.size() > 64 * 1024)
                       {
                           setState("Could not read the desktop client file.");
                           return;
                       }
                       const auto cfg = CalendarClient::parseConfig(file.read(65536));
                       if (cfg.isEmpty())
                       {
                           setState("Select a Google OAuth client JSON downloaded for a Desktop app.");
                           return;
                       }
                       setState("Complete Google sign-in in your browser.", "login");
                       client_.authorize(cfg, write, gmail);
                   });
}
QVariantMap CalendarController::reviewMail(qint64 id, const QString &to, const QString &subject, const QString &body)
{
    discardMailReview();
    if (!ready() || !canSend() || !app_) {
        setState("Connect Gmail and unlock interview storage before reviewing.", operation_);
        return {};
    }
    QVariantMap mail{{"id", id}, {"from", email()}, {"to", to.trimmed()}, {"subject", subject.trimmed()},
                     {"body", body}, {"attempt", QUuid::createUuid().toString(QUuid::Id128)}};
    const auto error = ThankYou::validate(mail);
    if (!error.isEmpty()) {
        setState(error);
        return {};
    }
    if (!b->tracker_.saveDraft(id, mail["subject"].toString(), body, false, mail["to"].toString())) {
        setState(b->status());
        return {};
    }
    review_ = mail;
    review_["account"] = client_.subject();
    review_["profile"] = profile_;
    review_["app"] = app_;
    review_["expires"] = QDateTime::currentSecsSinceEpoch() + 600;
    return mail;
}
void CalendarController::discardMailReview()
{
    review_.clear();
}
bool CalendarController::sendReviewed(const QString &attempt)
{
    if (busy())
        return false;
    const auto mail = review_;
    discardMailReview();
    if (attempt.isEmpty() || mail["attempt"] != attempt || mail["profile"] != profile_ || mail["app"] != app_ ||
        mail["expires"].toLongLong() <= QDateTime::currentSecsSinceEpoch() || mail["account"] != client_.subject() ||
        mail["from"] != email() || !canSend() || !ready()) {
        setState("Review the saved message again before sending.");
        return false;
    }
    try {
        store().reserveMail(profile_, app_, mail);
        sending_ = mail["id"].toLongLong();
        attempt_ = attempt;
        setState("Sending with Gmail…", "send");
        b->tracker_.refresh();
        client_.sendMail(mail);
        return true;
    } catch (const TrackerError &e) {
        setState(e.message);
        return false;
    }
}
void CalendarController::completeMail(const QString &messageId, bool uncertain, const QString &error)
{
    if (!sending_)
        return;
    const auto id = sending_;
    QString message = messageId.isEmpty() ? error : "Gmail accepted the message.";
    try {
        if (!uncertain)
            store().finishMail(profile_, id, attempt_, messageId);
    } catch (const TrackerError &) {
        uncertain = true;
        message = "Could not save a receipt. Check Gmail Sent before trying again.";
    }
    sending_ = 0;
    attempt_.clear();
    setState(message);
    b->tracker_.refresh();
    b->setStatus(message);
    emit mailFinished(id, message, !messageId.isEmpty() && !uncertain, uncertain);
}
bool CalendarController::resolveMail(qint64 id, bool wasSent)
{
    if (!usable() || busy())
        return false;
    try {
        store().resolveMail(profile_, app_, id, wasSent);
        b->tracker_.refresh();
        b->setStatus(wasSent ? "Marked sent after checking Gmail." : "Draft reopened. No email sent.");
        return true;
    } catch (const TrackerError &e) {
        setState(e.message);
        return false;
    }
}
void CalendarController::publish(qint64 key)
{
    if (!key || !ready() || !canCreate())
    {
        b->setStatus("Saved locally. Enable Google event creation and retry from Edit.");
        return;
    }
    try
    {
        const auto draft = store().preparePost(profile_, key, client_.subject());
        posting_ = key;
        setState("Adding to Google Calendar…", "create");
        b->setStatus(status_);
        b->tracker_.refresh();
        client_.createEvent(draft);
    }
    catch (const TrackerError &e)
    {
        setState("Saved locally. " + e.message);
        b->setStatus(status_);
    }
}
bool CalendarController::ready()
{
    if (!usable() || busy())
        return false;
    if (!client_.connected() || reconnect_)
    {
        setState("Connect Google Calendar first.");
        return false;
    }
    if (!store().vault.unlocked())
    {
        setState("Unlock interview storage in Privacy first.");
        return false;
    }
    return true;
}
void CalendarController::browse()
{
    if (!ready())
        return;
    clearResults();
    setState("Loading events…", "list");
    client_.list();
}
void CalendarController::select(int index)
{
    if (!ready() || index < 0 || index >= events_.size())
        return;
    setState("Checking event and interviewers…", "select");
    client_.select(events_[index].toMap());
}
void CalendarController::inspectEvent(qint64 key, bool launch)
{
    if (!key || !usable() || busy())
        return;
    source_ = {{"key",key}};
    if (!ready()) {
        source_["error"] = status_;
        emit changed();
        b->setStatus(status_);
        return;
    }
    try {
        sourceRef_ = store().eventReference(profile_, key);
    } catch (const TrackerError &e) {
        source_["error"] = e.message;
        b->setStatus(e.message);
        setState(e.message);
        return;
    }
    setState("Checking Google Calendar…", launch ? "launch" : "source");
    client_.loadSource(sourceRef_);
}

void CalendarController::closeSource(qint64 key)
{
    if (!key || operation_ == "launch" || source_.value("key").toLongLong() != key)
        return;
    if (operation_ == "source") {
        client_.cancel();
        setState({});
    }
    source_.clear();
    sourceRef_.clear();
    emit changed();
}

void CalendarController::openWeb(const QUrl &url)
{
    if (!usable() || !store().vault.unlocked())
        return;
    if (url.isEmpty() || !QDesktopServices::openUrl(url))
        b->setStatus("Could not open this link in the system browser.");
    else
        b->setStatus("Opened in the system browser.");
}
void CalendarController::openCalendar(const QString &url)
{
    openWeb(EventLinks::calendar(url));
}
void CalendarController::openEmail(const QString &url)
{
    openWeb(EventLinks::message(url));
}
void CalendarController::searchGmail(const QString &title)
{
    openWeb(EventLinks::search(title, email()));
}

void CalendarController::refresh()
{
    if (!ready())
        return;
    clearResults();
    skipped_ = 0;
    try
    {
        auto links = store().calendarLinks(profile_, true);
        const auto excluded =
            links.removeIf([this](const QVariant &v) { return v.toMap()["subject"] != client_.subject(); });
        if (links.isEmpty())
        {
            setState(excluded ? "Linked interviews belong to a different Google account."
                              : "No upcoming interviews linked to this account.");
            return;
        }
        setState("Checking linked interviews…", "check");
        client_.refresh(links);
    }
    catch (const TrackerError &e)
    {
        setState(e.message);
    }
}
bool CalendarController::link(qint64 meeting, const QString &round, const QVariantList &contacts,
                              qint64 application, const QVariantMap &firm)
{
    const auto destination = meeting || (!application && firm.isEmpty()) ? app_ : application;
    if (!ready() || selection_.isEmpty() || (!destination && firm.isEmpty()))
        return false;
    try
    {
        store().linkCalendar(profile_, destination, meeting, client_.subject(), selection_, round, contacts, firm);
        clearResults();
        if (firm.isEmpty())
            b->tracker_.refresh();
        else
            emit b->dataChanged();
        setState("Calendar event linked.");
        return true;
    }
    catch (const TrackerError &e)
    {
        setState(e.message);
        return false;
    }
}
bool CalendarController::resolve(qint64 meeting, const QString &action, const QString &revision)
{
    if (!usable() || busy() || !app_ || (action != "unlink" && !ready()))
        return false;
    try
    {
        store().resolveCalendar(profile_, app_, meeting, client_.subject(), action, revision);
        if (action == "unlink")
            closeSource(meeting);
        if (action == "cancel" && b->tracker_.nextMeeting_ == meeting)
            b->tracker_.nextMeeting_ = 0;
        b->tracker_.refresh();
        b->setStatus("Updated this interview locally.");
        return true;
    }
    catch (const TrackerError &e)
    {
        b->setStatus(e.message);
        return false;
    }
}
} // namespace ic
