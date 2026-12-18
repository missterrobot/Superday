#pragma once
#include "calendar/CalendarClient.h"
#include <QMap>

namespace ic
{
class Backend;
class TrackerStore;
class CalendarController final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString email READ email NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString warning READ warning NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool reconnect READ reconnect NOTIFY changed)
    Q_PROPERTY(bool canCreate READ canCreate NOTIFY changed)
    Q_PROPERTY(bool canSend READ canSend NOTIFY changed)
    Q_PROPERTY(qint64 sending READ sending NOTIFY changed)
    Q_PROPERTY(bool saved READ saved NOTIFY changed)
    Q_PROPERTY(bool usingSuperday READ usingSuperday NOTIFY changed)
    Q_PROPERTY(QVariantList accounts READ accounts NOTIFY changed)
    Q_PROPERTY(bool canCancelLogin READ canCancelLogin NOTIFY changed)
    Q_PROPERTY(QVariantList events READ events NOTIFY resultsChanged)
    Q_PROPERTY(QVariantMap selection READ selection NOTIFY resultsChanged)
    Q_PROPERTY(QVariantMap eventSource READ eventSource NOTIFY changed)
  public:
    explicit CalendarController(Backend *owner);
    void initialize();
    void beforeLive();
    bool forgetProfile(qint64 profile);
    QString email() const { return client_.email(); }
    QString status() const { return status_; }
    QString warning() const { return warning_; }
    bool busy() const { return !operation_.isEmpty(); }
    bool reconnect() const { return reconnect_; }
    bool canCreate() const { return client_.canCreate() && !reconnect_; }
    bool canSend() const { return client_.canSend() && !reconnect_; }
    qint64 sending() const { return sending_; }
    bool saved() const { return accounts_.value(slot_).stored; }
    bool usingSuperday() const;
    QVariantList accounts() const;
    bool canCancelLogin() const { return operation_ == "login" || operation_ == "add" || operation_ == "picker"; }
    QVariantList events() const { return events_; }
    QVariantMap selection() const { return selection_; }
    QVariantMap eventSource() const { return source_; }
    Q_INVOKABLE void inspectEvent(qint64 key, bool launch = false);
    Q_INVOKABLE void closeSource(qint64 key);
    Q_INVOKABLE void openCalendar(const QString &url);
    Q_INVOKABLE void openEmail(const QString &url);
    Q_INVOKABLE void searchGmail(const QString &title);
    Q_INVOKABLE void signIn(bool write = false, bool gmail = false);
    Q_INVOKABLE void useSuperdayCalendar();
    Q_INVOKABLE void addAccount();
    Q_INVOKABLE void useAccount(const QString &id);
    Q_INVOKABLE void removeAccount(const QString &id, bool revoke = false);
    Q_INVOKABLE QVariantMap reviewMail(qint64 id, const QString &to, const QString &subject, const QString &body);
    Q_INVOKABLE void discardMailReview();
    Q_INVOKABLE bool sendReviewed(const QString &attempt);
    Q_INVOKABLE bool resolveMail(qint64 id, bool wasSent);
    Q_INVOKABLE void publish(qint64 key);
    Q_INVOKABLE void disconnectCalendar(bool revoke);
    Q_INVOKABLE void browse();
    Q_INVOKABLE void select(int index);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool link(qint64 meeting, const QString &round, const QVariantList &contacts,
                          qint64 application = 0, const QVariantMap &firm = {});
    Q_INVOKABLE bool resolve(qint64 meeting, const QString &action, const QString &revision);
  signals:
    void changed();
    void resultsChanged();
    void mailFinished(qint64 id, const QString &message, bool accepted, bool uncertain);

  private:
    Backend *b;
    // A second OAuth flow must never inherit the active account's identity,
    // refresh token or grants. Only a verified login can change the selection.
    CalendarClient client_, linking_;
    struct Account {
        QJsonObject credentials;
        bool stored = false;
        bool reconnect = false;
        bool unsaved = false;
    };
    QMap<QString, Account> accounts_;
    qint64 profile_ = 0, app_ = 0, posting_ = 0;
    qint64 sending_ = 0;
    QVariantMap review_;
    QString attempt_;
    void completeMail(const QString &messageId, bool uncertain, const QString &error);
    QString slot_, operation_, status_, warning_;
    QVariantList events_;
    QVariantMap selection_;
    QVariantMap source_, sourceRef_;
    void openWeb(const QUrl &url);
    int serial_ = 0, skipped_ = 0;
    bool reconnect_ = false, autoCheck_ = false;
    TrackerStore &store();
    void workspace();
    void updateSuperdayCalendar(bool reauthorized = false);
    QString calendarPreference() const;
    void setState(const QString &message, const QString &activity = {});
    void clearResults();
    void startAdding(const QJsonObject &config, bool write, bool gmail);
    void activate(QString slot);
    bool forgetSlot(qint64 profile, const QString &slot);
    void saveAccount(const QString &id, const QJsonObject &account);
    bool usable() const;
    bool ready();
};
} // namespace ic
