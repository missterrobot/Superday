#include "app/AccountController.h"
#include "account/WorkspaceBackup.h"
#include "app/Backend.h"
#include "app/SpeechHistory.h"
#include "platform/common/PlatformInfo.h"
#include "security/CredentialStore.h"
#include <QDesktopServices>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickWindow>
#include <QWindow>
#include <QDateTime>
#include <QJsonDocument>

namespace ic {
namespace {
const QString accountKey = QStringLiteral("superday.account");
}
AccountController::AccountController(Backend *owner) : QObject(owner), b(owner)
{
    QString error;
    const auto saved = QJsonDocument::fromJson(CredentialStore::loadNamed(accountKey, &error).toUtf8()).object();
    if (saved["identity"].toBool() && !saved["email"].toString().isEmpty()
        && !saved["sub"].toString().isEmpty() && !saved["refresh_token"].toString().isEmpty())
        identity_.restore(saved);
    if (!error.isEmpty()) {
        status_ = "Could not open the saved sign-in. Unlock your system credential store.";
        problem_ = true;
    }
    root_ = WorkspaceBackup::accountRoot(appDataDirectory(), identity_.subject());
    directory_ = identity_.connected() ? WorkspaceBackup::current(root_) : root_;
    if (directory_.isEmpty()) {
        identity_.restore({});
        root_ = directory_ = appDataDirectory();
        status_ = "The saved account workspace could not be opened. Using local data only.";
        problem_ = true;
    }
    connect(&identity_, &CalendarClient::browserRequested, this, [this](const QUrl &url) {
        update(identity_.connected() ? "Confirm Google permissions in your browser." : "Complete sign-in in your browser.", false, true);
        if (!QDesktopServices::openUrl(url)) {
            cancel();
            update("Could not open your browser.", true);
        }
    });
    connect(&identity_, &CalendarClient::authorizationReceived, this, [this] {
        update("Verifying your Google account…", false, true);
    });
    connect(&identity_, &CalendarClient::failed, this, [this](const QString &s, bool reconnect) {
        if (!login_ && reconnect) reconnect_ = true;
        if (syncing_) syncFinished(s, true);
        else update(s, true);
    });
    connect(&identity_, &CalendarClient::authenticated, this, &AccountController::persist);
    connect(&drive_, &DriveBackup::failed, this, [this](const QString &s) { update(s, true); });
    connect(&drive_, &DriveBackup::listed, this, [this](const QVariantList &rows) {
        backups_ = rows;
        update(uploaded_ ? "Backup saved." : rows.isEmpty() ? "No cloud backups yet." : QString());
    });
    connect(&drive_, &DriveBackup::uploaded, this, [this] {
        uploaded_ = true;
        update("Backup saved. Refreshing…", false, true);
        identity_.driveAccess([this](const QString &token) { drive_.list(token); });
    });
    connect(&drive_, &DriveBackup::downloaded, this, [this](const QByteArray &data) {
        QString error;
        if (!ready())
            return;
        const bool managedBackup = data.startsWith("SUPERDAY2");
        const QString key = managedBackup ? identity_.syncKey() : pendingPhrase_;
        if (data.startsWith("SUPERDAY1") && pendingPhrase_.isEmpty()) {
            const int selected = pendingBackup_;
            update("Use the original passphrase to restore this older backup.", true);
            emit legacyBackupRequested(selected);
            return;
        }
        if (!WorkspaceBackup::restore(data, root_, identity_.subject(), key, error, b->db_.get(), managedBackup)) {
            update(error, true);
            return;
        }
        keepLocalTranscriptionSettings(root_);
        pendingPhrase_.clear();
        emit reopen();
    });
    connect(b, &Backend::sessionChanged, this, [this] {
        if (busy_ && b->sessionOpen())
            cancel();
    });
}

QString AccountController::credential(const QString &name) const
{
    return identity_.connected() ? name + "-" + QFileInfo(root_).fileName() : name;
}
bool AccountController::temporary() const
{
    return identity_.connected() && CredentialStore::namedSessionOnly(accountKey);
}
void AccountController::update(const QString &message, bool error, bool working)
{
    if (!working) {
        calendarProfile_ = 0;
        pendingPhrase_.clear();
        pendingBackup_ = -1;
        login_ = uploaded_ = reconnecting_ = false;
    }
    busy_ = working;
    status_ = message;
    problem_ = error;
    emit changed();
}
bool AccountController::ready()
{
    if (b->sessionOpen() || b->chatgpt_.updatingCredentials() || b->practiceListening_ || b->audioTestOnly_ || b->examplePlayback_ != "stopped"
        || b->calendar_.busy() || b->materialBusy_ || b->whisperBusy_ || b->whisperLoading() || b->talkTrackDraftBusy_
        || b->wordsmithBusy_ || !b->activeModelDownloads().isEmpty() || b->history_->finishing()) {
        update("Finish the current session or task first.", true);
        return false;
    }
    b->flushCallNotes();
    if (b->pendingNoteSession_) {
        update("Save your pending notes first.", true);
        return false;
    }
    return true;
}
void AccountController::keepLocalTranscriptionSettings(const QString &root)
{
    // Only reuse the model path and compute choice from this device.
    const auto dir = WorkspaceBackup::current(root);
    if (dir.isEmpty())
        return;
    Database target(dir + "/interview-copilot.sqlite");
    if (!target.isOpen())
        return;
    for (const auto &name : {"whisper.modelPath", "whisper.compute"}) {
        const auto value = b->db_->preference(name);
        if (!value.isEmpty())
            target.setPreference(name, value);
    }
}
void AccountController::persist(const QJsonObject &credentials)
{
    const auto root = WorkspaceBackup::accountRoot(appDataDirectory(), identity_.subject());
    const bool firstSignIn = login_ && root_ != root;
    if (firstSignIn) {
        const auto target = WorkspaceBackup::current(root);
        const bool newWorkspace = !target.isEmpty() && !QFileInfo::exists(target + "/interview-copilot.sqlite");
        if (target.isEmpty() || !ready()) {
            identity_.restore({});
            update("Could not open the account workspace. Try again.", true);
            return;
        }
        // Reserve guest work for the first account even if Drive is offline
        // or already populated. A later login must never inherit that work.
        if (directory_ == appDataDirectory() && b->db_->preference("local.importOwner").isEmpty() &&
            !b->db_->setPreference("local.importOwner", QFileInfo(root).fileName())) {
            identity_.restore({});
            update("Could not save the local workspace owner. Try again.", true);
            return;
        }
        if (newWorkspace)
            keepLocalTranscriptionSettings(root);
    }
    CredentialStore::storeNamed(accountKey, QString::fromUtf8(QJsonDocument(credentials).toJson(QJsonDocument::Compact)), nullptr);
    if (!login_) {
        emit changed();
        emit credentialsUpdated(false, 0);
        return;
    }
    // The OAuth client has verified the subject. Keep editors and the native
    // window alive only if both the workspace and its protection still match.
    if (!reconnecting_ || root_ != root || WorkspaceBackup::current(root) != directory_
        || (managed_ && identity_.syncKey() != syncPhrase_)) {
        emit reopen();
        return;
    }
    const auto requested = calendarProfile_;
    const bool resumeSync = reconnect_ || !syncEnabled();
    reconnect_ = false;
    if (!syncEnabled() && !legacyLocked_)
        loadSyncProtection();
    if (resumeSync && syncEnabled() && sync_.conflicts().isEmpty()) {
        syncStatus_ = "Checking Google Drive…";
        syncProblem_ = false;
        QTimer::singleShot(900, this, [this] { syncNow(); });
    }
    update({});
    emit credentialsUpdated(true, requested);
}
void AccountController::signIn()
{
    beginSignIn(0);
}
void AccountController::beginSignIn(qint64 calendarProfile)
{
    if (busy_ || !ready()) return;
    const auto config = CalendarClient::desktopConfig();
    if (config.isEmpty()) {
        update("This build needs a Superday Google client ID. Contact the app distributor.", true);
        return;
    }
    login_ = true;
    calendarProfile_ = calendarProfile;
    reconnecting_ = identity_.connected();
    identity_.authorizeAccount(config, true);
}
void AccountController::retrySignIn()
{
    if (waitingForGoogle() && !b->sessionOpen())
        identity_.retryAccount();
}
void AccountController::signOut()
{
    if (busy_ || !ready() || !identity_.connected())
        return;
    QString error;
    if (!CredentialStore::clearNamed(accountKey, &error) && !error.isEmpty()) {
        update("Could not clear the saved account. Unlock the credential store and retry.", true);
        return;
    }
    emit reopen();
}
void AccountController::cancel()
{
    if (syncing_) {
        sync_.cancel();
        syncing_ = false;
        syncStatus_ = "Sync canceled";
    }
    identity_.cancel();
    drive_.cancel();
    update("Canceled.");
}
bool AccountController::idle() const
{
    return !b->sessionOpen() && !b->chatgpt_.updatingCredentials() && !b->practiceListening_ && !b->audioTestOnly_ && b->examplePlayback_ == "stopped"
           && !b->calendar_.busy() && !b->materialBusy_ && !b->whisperBusy_ && !b->whisperLoading() && !b->talkTrackDraftBusy_
           && !b->wordsmithBusy_ && b->activeModelDownloads().isEmpty() && !b->history_->finishing()
           && !b->pendingNoteSession_ && !b->filePickerOpen_ && !b->debrief_.busy()
           && !b->tracker_.property("busy").toBool() && !b->canUndoDelete_;
}
void AccountController::initializeSync()
{
    if (!identity_.connected() || !b->db_->isOpen())
        return;
    auto &vault = b->tracker_.vault();
    sync_.configure(*b->db_, vault, root_, identity_.subject(), appDataDirectory());
    connect(&sync_, &WorkspaceSync::finished, this, &AccountController::syncFinished);
    connect(&sync_, &WorkspaceSync::applied, this, [this] {
        const auto dir = WorkspaceBackup::current(root_);
        if (!dir.isEmpty()) {
            Database target(dir + "/interview-copilot.sqlite");
            if (target.isOpen()) {
                rememberSync(target);
                target.setPreference("sync.firstCheck", "done");
                for (const auto &key : {"whisper.modelPath","whisper.compute"}) {
                    const auto value = b->db_->preference(key);
                    if (!value.isEmpty()) target.setPreference(key, value);
                }
            }
        }
        emit reopen();
    });
    loadSyncProtection();
    connect(&poll_, &QTimer::timeout, this, [this] {
        if (busy_ || reconnect_ || !syncEnabled() || !sync_.conflicts().isEmpty() || !idle())
            return;
        ++ticks_;
        // Idle devices only poll once per minute. Local saves are picked up sooner.
        if (ticks_ >= (syncProblem_ ? 12 : 6) || (!syncProblem_ && sync_.changedLocally()))
            syncNow();
    });
    poll_.start(10000);
    if (syncEnabled())
        QTimer::singleShot(900, this, [this] { syncNow(); });
}
void AccountController::loadSyncProtection()
{
    if (connected()) {
        const auto mode = b->db_->preference("sync.protection");
        const bool oldSync = b->db_->preference("sync.enabled") == "1" && mode != "account"
                             && (mode == "passphrase" || !b->db_->preference("sync.state").isEmpty()
                                 || identity_.syncKey().isEmpty());
        if (oldSync)
            syncPhrase_ = CredentialStore::loadNamed(credential("sync"), nullptr);
        if (!oldSync) {
            syncPhrase_ = identity_.syncKey();
            managed_ = !syncPhrase_.isEmpty();
        }
        if (syncPhrase_.isEmpty() && oldSync) {
            legacyLocked_ = syncProblem_ = true;
            syncStatus_ = "This workspace uses your original sync passphrase.";
        }
        if (syncEnabled()) {
            syncStatus_ = "Checking Google Drive…";
            unlockNotes();
        }
    }
}
void AccountController::unlockNotes()
{
    auto &vault = b->tracker_.vault();
    if (vault.initialized() && !vault.unlocked() && vault.usePassphrase(syncPhrase_))
        b->tracker_.refresh();
}
void AccountController::unlockLegacy(const QString &phrase)
{
    if (!legacyLocked_ || !connected() || busy_ || phrase.size() < 12 || !ready()) return;
    sync_.cancel();
    managed_ = false;
    legacyLocked_ = false;
    syncPhrase_ = phrase;
    unlockNotes();
    syncNow();
}
void AccountController::rememberSync(Database &db)
{
    // Managed keys live only in the sign-in credential and are removed on
    // sign-out. Never send an existing user passphrase to the login service.
    if (!managed_ && CredentialStore::loadNamed(credential("sync"), nullptr) != syncPhrase_ &&
        !CredentialStore::storeNamed(credential("sync"), syncPhrase_, nullptr))
        syncStatus_ += " · session only";
    const QString mode = managed_ ? "account" : "passphrase";
    if (db.preference("sync.protection") != mode) db.setPreference("sync.protection", mode);
    if (db.preference("sync.enabled") != "1") db.setPreference("sync.enabled","1");
}
void AccountController::syncNow(const QString &choice)
{
    if (busy_ || !connected() || !syncEnabled()) return;
    if (!idle()) {
        syncStatus_ = "Waiting for the current session or task";
        emit changed();
        return;
    }
    ticks_ = 0;
    busy_ = syncing_ = true;
    syncProblem_ = false;
    syncStatus_ = "Syncing…";
    emit changed();
    identity_.driveAccess([this, choice](const QString &token) {
        sync_.start(token, syncPhrase_, [this] {
            if (!idle()) return false;
            // A modal editor may still be open when the app is in the background.
            for (auto *window : QGuiApplication::topLevelWindows()) {
                auto *quick = qobject_cast<QQuickWindow *>(window);
                if (!quick || !quick->isVisible()) continue;
                const auto *focus = quick->activeFocusItem();
                if ((focus && focus->flags().testFlag(QQuickItem::ItemAcceptsInputMethod))
                    || quick->property("workspaceDialogOpen").toBool())
                    return false;
            }
            return true;
        }, choice, managed_);
    });
}
void AccountController::syncFinished(const QString &message, bool problem)
{
    busy_ = syncing_ = false;
    syncStatus_ = message;
    syncProblem_ = problem;
    if (problem && sync_.needsLegacyKey()) {
        legacyLocked_ = true;
        syncPhrase_.clear();
    }
    if (message == "Up to date") {
        syncStatus_ = "Synced at " + QTime::currentTime().toString("h:mm AP");
        rememberSync(*b->db_);
    }
    emit changed();
}
void AccountController::refresh()
{
    if (busy_ || !ready() || !connected())
        return;
    update("Checking backups…", false, true);
    identity_.driveAccess([this](const QString &token) { drive_.list(token); });
}
void AccountController::save()
{
    if (busy_ || !ready() || !connected() || !syncEnabled())
        return;
    QString error;
    const auto data = WorkspaceBackup::createSync(*b->db_, b->tracker_.vault(), identity_.subject(), syncPhrase_, {}, error, managed_);
    if (data.isEmpty()) {
        update(error, true);
        return;
    }
    update("Saving encrypted backup…", false, true);
    identity_.driveAccess([this, data](const QString &token) { drive_.upload(token, data); });
}
void AccountController::restore(int index, const QString &phrase)
{
    if (busy_ || !ready() || !connected() || index < 0 || index >= backups_.size() || (!phrase.isEmpty() && phrase.size() < 12))
        return;
    pendingBackup_ = index;
    pendingPhrase_ = phrase;
    const auto id = backups_[index].toMap()["id"].toString();
    update("Restoring workspace…", false, true);
    identity_.driveAccess([this, id](const QString &token) { drive_.download(token, id); });
}
} // namespace ic
