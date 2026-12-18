#pragma once
#include "account/DriveBackup.h"
#include "account/WorkspaceSync.h"
#include <QTimer>
#include "calendar/CalendarClient.h"

namespace ic {
class Backend;
class AccountController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString email READ email NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool waitingForGoogle READ waitingForGoogle NOTIFY changed)
    Q_PROPERTY(bool temporary READ temporary NOTIFY changed)
    Q_PROPERTY(bool problem READ problem NOTIFY changed)
    Q_PROPERTY(bool reconnect READ reconnect NOTIFY changed)
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    Q_PROPERTY(bool calendarEnabled READ calendarEnabled NOTIFY changed)
    Q_PROPERTY(QVariantList backups READ backups NOTIFY changed)
    Q_PROPERTY(bool syncEnabled READ syncEnabled NOTIFY changed)
    Q_PROPERTY(QString syncStatus READ syncStatus NOTIFY changed)
    Q_PROPERTY(bool syncProblem READ syncProblem NOTIFY changed)
    Q_PROPERTY(bool needsLegacyKey READ needsLegacyKey NOTIFY changed)
    Q_PROPERTY(QVariantList conflicts READ conflicts NOTIFY changed)
public:
    explicit AccountController(Backend *owner);
    QString workspace() const { return directory_; }
    QString credential(const QString &name) const;
    QString email() const { return identity_.email(); }
    QString status() const { return status_; }
    bool busy() const { return busy_; }
    bool waitingForGoogle() const { return login_ && identity_.waitingForAccount(); }
    bool temporary() const;
    bool problem() const { return problem_; }
    bool reconnect() const { return reconnect_; }
    bool connected() const { return identity_.driveEnabled(); }
    bool calendarEnabled() const { return identity_.calendarEnabled(); }
    bool reconnecting() const { return reconnecting_; }
    QVariantList backups() const { return backups_; }
    bool syncEnabled() const { return !syncPhrase_.isEmpty(); }
    QString syncStatus() const { return syncStatus_; }
    bool syncProblem() const { return syncProblem_; }
    bool needsLegacyKey() const { return legacyLocked_; }
    bool applyingSync() const { return syncing_; }
    QVariantList conflicts() const { return sync_.conflicts(); }
    void initializeSync();
    Q_INVOKABLE void signIn();
    Q_INVOKABLE void retrySignIn();
    Q_INVOKABLE void unlockLegacy(const QString &phrase);
    Q_INVOKABLE void syncNow(const QString &choice = {});
    Q_INVOKABLE void signOut();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void save();
    Q_INVOKABLE void restore(int index, const QString &phrase);
    Q_INVOKABLE void cancel();
signals:
    void changed();
    void credentialsUpdated(bool reauthorized, qint64 calendarProfile);
    void reopen();
    void legacyBackupRequested(int index);
private:
    friend class CalendarController;
    Backend *b;
    CalendarClient identity_;
    DriveBackup drive_;
    WorkspaceSync sync_;
    QTimer poll_;
    QString syncPhrase_, syncStatus_;
    bool syncing_ = false, syncProblem_ = false;
    bool managed_ = false, legacyLocked_ = false, reconnect_ = false;
    int pendingBackup_ = -1;
    qint64 calendarProfile_ = 0;
    void beginSignIn(qint64 calendarProfile);
    void loadSyncProtection();
    void rememberSync(Database &db);
    void unlockNotes();
    int ticks_ = 0;
    bool idle() const;
    void syncFinished(const QString &message, bool problem);
    QString root_, directory_, status_, pendingPhrase_;
    QVariantList backups_;
    bool busy_ = false, problem_ = false, login_ = false, uploaded_ = false, reconnecting_ = false;
    void keepLocalTranscriptionSettings(const QString &root);
    void update(const QString &message, bool problem = false, bool busy = false);
    bool ready();
    void persist(const QJsonObject &credentials);
};
} // namespace ic
