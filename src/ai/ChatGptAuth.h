#pragma once

#include <QDateTime>
#include <QUrl>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTcpServer>
#include <QTimer>
#include <QPointer>
#include <functional>

namespace ic {

struct ChatGptAccount {
    bool signedIn = false;
    bool inferenceAllowed = false;
    QString email;
    QString subject;
    QString clientId;
    QString error;
    QStringList scopes;
};

class ChatGptAuth : public QObject {
    Q_OBJECT
public:
    enum class InferenceMode { Standard, Live, Draft, Debrief };

    explicit ChatGptAuth(QObject *parent = nullptr);

    void setHostId(const QString &hostId);
    QString hostId() const { return hostId_; }
    ChatGptAccount account() const { return account_; }
    bool updatingCredentials() const { return !pendingNonce_.isEmpty() || !refreshWaiters_.isEmpty(); }
    void restore(const QByteArray &storedJson);

    void cancelDebrief();
    void startSignIn();
    void disconnectAccount();
    using Models = QList<QPair<QString, QString>>;
    static QString quickModel(const Models &models);
    void listModels(const std::function<void(QList<QPair<QString, QString>>, QString)> &done);
    void infer(const QString &model, const QString &instructions, const QString &user,
               const std::function<void(const QString &chunk)> &onChunk,
               const std::function<void(bool, QString, QString)> &done,
               InferenceMode mode = InferenceMode::Standard,
               const std::function<bool()> &stillCurrent = {});

signals:
    void accountChanged();
    void signInFailed(const QString &message);
    void credentialBlobChanged(const QByteArray &json);
    void browserAuthorizationRequested(const QUrl &url);

private:
    void listModelsAttempt(const std::function<void(Models, QString)> &done, bool retry);
    void inferAttempt(const QString &model, const QString &instructions, const QString &user,
                      const std::function<void(const QString &)> &onChunk,
                      const std::function<void(bool, QString, QString)> &done, InferenceMode mode,
                      const std::function<bool()> &stillCurrent, bool canRetry);
    void beginAuthorization(bool freshRegistration);
    enum class BrowserResult { Connected, Cancelled, Failed };
    void finishBrowser(BrowserResult result);
    void exchangeCode(const QString &code, const QString &callbackClientId);
    void acceptTokenResponse(const QJsonObject &token, const QString &nonce, const QString &clientId);
    void refresh(const std::function<void(bool, QString)> &done);
    void ensureAccess(const std::function<void(bool, QString)> &done);
    QByteArray credentialJson() const;

    QPointer<QNetworkReply> debriefReply_;
    QNetworkAccessManager network_;
    QTcpServer server_;
    QPointer<QTcpSocket> callbackSocket_;
    QTimer callbackTimeout_;
    ChatGptAccount account_;
    QString hostId_;
    QString accessToken_;
    QString refreshToken_;
    QString idToken_;
    QString pendingState_;
    QString pendingNonce_;
    QString pendingVerifier_;
    QString pendingRedirect_;
    QString pendingClientId_;
    QDateTime accessExpires_;
    QList<std::function<void(bool, QString)>> refreshWaiters_;
};

}  // namespace ic
