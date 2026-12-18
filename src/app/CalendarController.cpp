#include "app/CalendarController.h"
#include "app/Backend.h"
#include "calendar/EventLinks.h"
#include "calendar/ThankYou.h"
#include "platform/common/InterviewKey.h"
#include <QDesktopServices>
#include <QJsonDocument>
#include <QUuid>
#include <utility>
namespace ic
{
namespace {
// This entry lives only in memory. It never names a keyring item or a database slot.
const QString superdaySlot = QStringLiteral("superday");
}
CalendarController::CalendarController(Backend *owner) : QObject(owner), b(owner) {}
TrackerStore &CalendarController::store()
{
    return b->tracker_.store_;
}
void CalendarController::initialize()
{
    connect(&b->tracker_, &OpportunityTracker::changed, this, &CalendarController::workspace);
    connect(&b->account_, &AccountController::credentialsUpdated, this, [this](bool reauthorized, qint64 requested) {
        const bool requestedHere = requested && requested == profile_ && usable();
        if (requestedHere && b->account_.calendarEnabled() && b->preference(calendarPreference()) == "off"
            && !b->db_->setPreference(calendarPreference(), "on")) {
            setState("Could not save this profile’s Calendar preference.");
            return;
        }
        updateSuperdayCalendar(reauthorized);
        if (requestedHere && !b->account_.calendarEnabled())
            setState("Calendar access was not granted.");
        else if (reauthorized && usingSuperday() && !busy())
            setState("Using your Superday calendar.");
        else
            emit changed();
        if (reauthorized)
            workspace();
    });
    const auto openBrowser = [this](const QUrl &url) {
        if (!QDesktopServices::openUrl(url)) {
            client_.cancel();
            linking_.cancel();
            setState("Could not open Google in the system browser.");
        }
    };
    connect(&client_, &CalendarClient::browserRequested, this, openBrowser);
    connect(&linking_, &CalendarClient::browserRequested, this, openBrowser);
    connect(&linking_, &CalendarClient::failed, this, [this](const QString &reason, bool) {
        setState(reason + (client_.connected() ? " Your active account is unchanged." : ""));
    });
    connect(&linking_, &CalendarClient::authenticated, this, [this](QJsonObject account) {
        linking_.restore({});
        if (!usable() || operation_ != "add")
            return;
        for (const auto &saved : std::as_const(accounts_)) {
            if (saved.credentials["sub"] == account["sub"]) {
                setState("That Google account is already linked. Select it and use Reconnect to update access.");
                return;
            }
        }
        const auto slot = "google-calendar-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
        saveAccount(slot, account);
        activate(slot);
    });
    connect(&client_, &CalendarClient::failed, this,
            [this](const QString &s, bool reconnect)
            {
                reconnect_ |= reconnect;
                if (accounts_.contains(slot_))
                    accounts_[slot_].reconnect = reconnect_;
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
                if (usingSuperday()) {
                    if (operation_ != "login") {
                        if (!b->account_.reconnecting())
                            b->account_.identity_.renewCalendarConnection(accounts_.value(slot_).credentials, account);
                        return;
                    }
                    // Explicit write/Gmail upgrades have their own profile
                    // credential. Never overwrite the account's Drive token.
                    accounts_.remove(superdaySlot);
                    slot_ = "google-calendar-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
                }
                saveAccount(slot_, account);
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
    // Drive may have finished refreshing the shared token during a Calendar
    // request. Keep the request alive, then pick up the new token when idle.
    if (activity.isEmpty() && usingSuperday() && !client_.matchesConnection(accounts_.value(slot_).credentials))
        client_.restore(accounts_.value(slot_).credentials);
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
    linking_.restore({});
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
bool CalendarController::usingSuperday() const
{
    return slot_ == superdaySlot;
}
QString CalendarController::calendarPreference() const
{
    return QStringLiteral("calendar.superday.%1").arg(profile_);
}
void CalendarController::updateSuperdayCalendar(bool reauthorized)
{
    if (!profile_)
        return;
    auto view = b->account_.identity_.calendarConnection();
    if (b->preference(calendarPreference()) == "off")
        view = {};
    for (auto it = accounts_.cbegin(); !view.isEmpty() && it != accounts_.cend(); ++it) {
        if (it.key() != superdaySlot && it.value().credentials["sub"] == view["sub"])
            view = {};
    }
    if (view.isEmpty()) {
        accounts_.remove(superdaySlot);
        if (usingSuperday()) {
            cancel();
            client_.restore({});
            slot_.clear();
            reconnect_ = autoCheck_ = false;
        }
        return;
    }
    auto &entry = accounts_[superdaySlot];
    if (!reauthorized && entry.credentials == view)
        return;
    entry = Account{view, !b->account_.temporary()};
    if (slot_.isEmpty() || usingSuperday()) {
        slot_ = superdaySlot;
        if (!busy())
            client_.restore(view);
        reconnect_ = false;
        autoCheck_ = true;
    }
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
        accounts_.clear();
        slot_.clear();
        reconnect_ = false;
        warning_.clear();
        autoCheck_ = false;
        if (profile)
        {
            try
            {
                const auto selected = store().calendarSlot(profile);
                for (const auto &slot : store().calendarSlots(profile))
                {
                    auto saved = QJsonDocument::fromJson(readInterviewKey(slot)).object();
                    if (saved["profile"].toString() != QString::number(profile) || saved["sub"].toString().isEmpty()
                        || saved["refresh_token"].toString().isEmpty() || saved["email"].toString().isEmpty())
                        saved = {};
                    accounts_.insert(slot, Account{saved, true});
                }
                if (accounts_.contains(selected)) {
                    slot_ = selected;
                    client_.restore(accounts_.value(slot_).credentials);
                    autoCheck_ = client_.connected();
                    if (!autoCheck_)
                        warning_ = "Unlock your system keyring and reopen Superday to restore the active Google account.";
                }
                updateSuperdayCalendar();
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
                           [this, profile, slot = slot_]
                           {
                               if (usable() && profile == profile_ && slot == slot_ && !busy() &&
                                   review_.isEmpty() && selection_.isEmpty() && events_.isEmpty())
                                   refresh();
                           });
    }
}
QVariantList CalendarController::accounts() const
{
    QVariantList result;
    for (auto it = accounts_.cbegin(); it != accounts_.cend(); ++it) {
        const auto &a = it.value();
        const QVariantMap row{{"id", it.key()}, {"email", a.credentials["email"].toString()},
                              {"superday", it.key() == superdaySlot},
                              {"active", it.key() == slot_}, {"stored", a.stored && !a.unsaved},
                              {"reconnect", a.reconnect}, {"write", a.credentials["calendarWrite"].toBool()},
                              {"send", a.credentials["gmailSend"].toBool()}};
        if (it.key() == slot_)
            result.prepend(row);
        else
            result.append(row);
    }
    return result;
}

void CalendarController::saveAccount(const QString &id, const QJsonObject &account)
{
    auto data = account;
    data["profile"] = QString::number(profile_);
    reconnect_ = false;
    bool stored = accounts_.value(id).stored;
    bool written = storeInterviewKey(id, QJsonDocument(data).toJson(QJsonDocument::Compact));
    if (written && !stored) {
        try {
            store().addCalendarSlot(profile_, id);
            stored = true;
        } catch (const TrackerError &) {
            written = false;
        }
    }
    // Clear the keyring adapter's session fallback for a new, unregistered key.
    // The controller retains its own temporary copy until the profile changes.
    if (!stored)
        removeInterviewKey(id);
    accounts_[id] = Account{data, stored, false, !written};
    warning_ = written ? QString() : "Could not save this sign-in. Unlock your keyring and reconnect.";
}

void CalendarController::activate(QString slot)
{
    const auto account = accounts_.value(slot);
    discardMailReview();
    clearResults();
    slot_ = slot;
    client_.restore(account.credentials);
    reconnect_ = account.reconnect;
    warning_ = account.unsaved ? "This sign-in is temporary. Unlock your keyring and reconnect to save it." : QString();
    autoCheck_ = client_.connected() && !reconnect_;
    setState(reconnect_ ? "Reconnect this Google account to continue." : "Active Google account updated.");
    workspace();
}

void CalendarController::useAccount(const QString &id)
{
    if (!usable() || busy() || id == slot_ || !accounts_.contains(id))
        return;
    const auto account = accounts_.value(id);
    if (account.credentials.isEmpty()) {
        setState("Unlock your system keyring and reopen Superday to use this account.");
        return;
    }
    try {
        if (id == superdaySlot)
            store().selectCalendarSlot(profile_, {});
        else if (account.stored)
            store().selectCalendarSlot(profile_, id);
        activate(id);
    } catch (const TrackerError &e) {
        setState(e.message);
    }
}

bool CalendarController::forgetSlot(qint64 profile, const QString &slot)
{
    if (!removeInterviewKey(slot)) {
        setState("Could not remove the saved Google sign-in. Unlock your keyring and retry.");
        return false;
    }
    store().removeCalendarSlot(profile, slot);
    return true;
}

bool CalendarController::forgetProfile(qint64 profile)
{
    try {
        auto registered = store().calendarSlots(profile);
        // Keep the current identity consistent if another key cannot be deleted.
        if (profile == profile_ && registered.removeOne(slot_))
            registered.append(slot_);
        for (const auto &id : std::as_const(registered)) {
            if (!forgetSlot(profile, id))
                return false;
            if (profile == profile_)
                accounts_.remove(id);
        }
    } catch (const TrackerError &e) {
        setState(e.message);
        return false;
    }
    if (profile == profile_) {
        cancel();
        client_.restore({});
        accounts_.clear();
        slot_.clear();
        warning_.clear();
        reconnect_ = autoCheck_ = false;
        setState({});
    }
    return true;
}

void CalendarController::removeAccount(const QString &id, bool revoke)
{
    if (busy() || !usable() || !accounts_.contains(id))
        return;
    if (revoke) {
        if (id == superdaySlot || id != slot_ || !client_.connected())
            return;
        discardMailReview();
        clearResults();
        setState("Revoking Google access…", "revoke");
        client_.revoke();
        return;
    }
    try {
        const auto subject = accounts_.value(id).credentials.value("sub").toString();
        if (id != superdaySlot && accounts_.value(id).stored && !forgetSlot(profile_, id))
            return;
        if (!subject.isEmpty() && subject == b->account_.identity_.subject()
            && !b->db_->setPreference(calendarPreference(), "off")) {
            setState("Could not save this profile’s Calendar preference.");
            if (id == superdaySlot)
                return;
        }
    } catch (const TrackerError &e) {
        setState(e.message);
        return;
    }
    accounts_.remove(id);
    if (id == slot_) {
        cancel();
        client_.restore({});
        slot_.clear();
        warning_.clear();
        reconnect_ = autoCheck_ = false;
        if (accounts_.contains(superdaySlot)) {
            activate(superdaySlot);
            return;
        }
    }
    setState("Disconnected. Local interviews and other Google accounts are unchanged.");
}

void CalendarController::disconnectCalendar(bool revoke)
{
    removeAccount(slot_, revoke);
}

void CalendarController::useSuperdayCalendar()
{
    if (!usable() || busy() || b->account_.busy() || !b->account_.identity_.connected())
        return;
    if (!b->account_.calendarEnabled() || (usingSuperday() && reconnect_)) {
        b->account_.beginSignIn(profile_);
        return;
    }
    if (!b->db_->setPreference(calendarPreference(), "on")) {
        setState("Could not save this profile’s Calendar preference.");
        return;
    }
    updateSuperdayCalendar();
    if (!usingSuperday()) {
        useAccount(superdaySlot);
        return;
    }
    setState("Using your Superday calendar.");
    workspace();
}

void CalendarController::signIn(bool write, bool gmail)
{
    if (!usable() || busy())
        return;
    discardMailReview();
    clearResults();
    if (!write && !gmail && b->account_.identity_.connected() && (usingSuperday() || accounts_.isEmpty())) {
        useSuperdayCalendar();
        return;
    }
    if (client_.connected())
    {
        setState("Complete sign-in in your browser.", "login");
        client_.authorize(accounts_.value(slot_).credentials, write, gmail);
        return;
    }
    if (saved())
    {
        setState("Unlock your system keyring to reconnect, or add a different account in Settings → Account.");
        return;
    }
    if (!accounts_.isEmpty()) {
        setState("Choose a linked account in Settings → Account first.");
        return;
    }
    startAdding(CalendarClient::desktopConfig(), write, gmail);
}

void CalendarController::addAccount()
{
    if (!usable() || busy())
        return;
    discardMailReview();
    clearResults();
    auto config = CalendarClient::desktopConfig();
    // Older connections can still supply the registered desktop client.
    for (const auto &a : std::as_const(accounts_)) {
        if (!a.credentials.isEmpty() && (config.isEmpty() || a.credentials["client_id"] == config["client_id"])) {
            config = a.credentials;
            break;
        }
    }
    startAdding(config, false, false);
}

void CalendarController::startAdding(const QJsonObject &config, bool write, bool gmail)
{
    if (config.isEmpty()) {
        setState("Google sign-in is unavailable in this build.");
        return;
    }
    setState("Choose a Google account in your browser and review the permissions.", "add");
    linking_.authorize({{"client_id", config["client_id"]}, {"client_secret", config["client_secret"]}}, write, gmail);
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
    if (!b->tracker_.ensureStorage())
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
