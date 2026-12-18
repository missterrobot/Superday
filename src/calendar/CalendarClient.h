#pragma once
#include <QDateTime>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QSet>
#include <QTcpServer>
#include <QTimer>
#include <QVariantMap>

namespace ic
{
class CalendarClient final : public QObject
{
    Q_OBJECT
  public:
    explicit CalendarClient(QNetworkAccessManager *transport = nullptr);
    ~CalendarClient() override;
    static QJsonObject parseConfig(const QByteArray &file);
    static QJsonObject desktopConfig();
    void authorizeAccount(const QJsonObject &config, bool drive);
    bool waitingForAccount() const { return server_.isListening() && pending_.value("identity").toBool(); }
    void retryAccount();
    bool driveEnabled() const { return connected() && account_["appData"].toBool(); }
    bool calendarEnabled() const { return connected() && account_["identity"].toBool() && account_["calendarRead"].toBool(); }
    QJsonObject calendarConnection() const;
    bool matchesConnection(const QJsonObject &view) const {
        return account_.value("sub") == view.value("sub") && account_.value("refresh_token") == view.value("refresh_token");
    }
    void renewCalendarConnection(const QJsonObject &previous, const QJsonObject &renewed);
    QString syncKey() const { return driveEnabled() ? account_.value("syncKey").toString() : QString(); }
    void driveAccess(const std::function<void(const QString &)> &done);
    static QVariantMap event(const QJsonObject &object, const QString &email);
    static bool sameOccurrence(const QVariantMap &link, const QVariantMap &event);
    void restore(const QJsonObject &credentials);
    QString email() const { return account_.value("email").toString(); }
    QString subject() const { return account_.value("sub").toString(); }
    bool connected() const { return !subject().isEmpty() && !account_.value("refresh_token").toString().isEmpty(); }
    bool canCreate() const { return connected() && account_.value("calendarWrite").toBool(); }
    bool canSend() const { return connected() && account_.value("gmailSend").toBool(); }
    void authorize(const QJsonObject &config, bool write = false, bool gmail = false);
    void sendMail(const QVariantMap &review);
    void createEvent(const QVariantMap &draft);
    void list();
    void select(const QVariantMap &entry);
    void loadSource(const QVariantMap &link);
    void refresh(const QVariantList &links);
    void revoke();
    void cancel();
  signals:
    void browserRequested(const QUrl &url);
    void authorizationReceived();
    void authenticated(const QJsonObject &credentials);
    void failed(const QString &message, bool reconnect);
    void listed(const QVariantList &events);
    void selected(const QVariantMap &event);
    void sourceReady(const QVariantMap &source);
    void created(const QVariantMap &event);
    void mailResult(const QString &messageId, bool uncertain, const QString &error);
    void checked(const QVariantMap &link, const QVariantMap &event);
    void refreshed(int verified, int unavailable);
    void revoked();

  private:
    QNetworkAccessManager *network_;
    QTcpServer server_;
    QPointer<QNetworkReply> active_;
    QTimer timeout_;
    QJsonObject account_, pending_;
    QString verifier_, state_, redirect_, access_;
    qint64 expires_ = 0;
    int serial_ = 0, verified_ = 0, unavailable_ = 0;
    QVariantList entries_;
    QSet<QString> pages_, eventIds_;
    QDateTime from_, until_;
    void fail(const QString &message, bool reconnect = false);
    void callback();
    void startAuthorization(const QJsonObject &config, bool write, bool gmail, bool identity, bool drive);
    void exchange(const QString &code, const std::function<void()> &done);
    void withToken(const std::function<void()> &done);
    void request(const QUrl &url, const QByteArray &post, const std::function<void(int, const QJsonObject &)> &done,
                 const QString &identityToken = {}, bool json = false);
    void listPage(const QString &page);
    void checkNext();
};
} // namespace ic
