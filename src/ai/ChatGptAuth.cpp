#include "ai/ChatGptAuth.h"

#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkProxy>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QUrlQuery>
#include <QUuid>

#include <openssl/bn.h>
#include <openssl/evp.h>
#include <openssl/rsa.h>

#include <memory>
#include <utility>

namespace ic {
namespace {

QString base64Url(const QByteArray &bytes)
{
    return QString::fromLatin1(bytes.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

QByteArray fromBase64Url(QString text)
{
    text.replace(QLatin1Char('-'), QLatin1Char('+'));
    text.replace(QLatin1Char('_'), QLatin1Char('/'));
    while (text.size() % 4)
        text.append(QLatin1Char('='));
    return QByteArray::fromBase64(text.toLatin1());
}

QByteArray randomBytes(int count)
{
    QByteArray out(count, Qt::Uninitialized);
    for (int i = 0; i < count; ++i)
        out[i] = char(QRandomGenerator::global()->generate() & 0xff);
    return out;
}

bool verifyRs256(const QByteArray &signingInput, const QByteArray &signature, const QByteArray &modulus,
                 const QByteArray &exponent)
{
    BIGNUM *n = BN_bin2bn(reinterpret_cast<const unsigned char *>(modulus.constData()), modulus.size(), nullptr);
    BIGNUM *e = BN_bin2bn(reinterpret_cast<const unsigned char *>(exponent.constData()), exponent.size(), nullptr);
    if (!n || !e) {
        BN_free(n);
        BN_free(e);
        return false;
    }
    RSA *rsa = RSA_new();
    if (!rsa || RSA_set0_key(rsa, n, e, nullptr) != 1) {
        RSA_free(rsa);
        BN_free(n);
        BN_free(e);
        return false;
    }
    EVP_PKEY *key = EVP_PKEY_new();
    if (!key || EVP_PKEY_assign_RSA(key, rsa) != 1) {
        RSA_free(rsa);
        EVP_PKEY_free(key);
        return false;
    }
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    const bool ok = ctx && EVP_DigestVerifyInit(ctx, nullptr, EVP_sha256(), nullptr, key) == 1
                    && EVP_DigestVerifyUpdate(ctx, signingInput.constData(), size_t(signingInput.size())) == 1
                    && EVP_DigestVerifyFinal(ctx, reinterpret_cast<const unsigned char *>(signature.constData()),
                                              size_t(signature.size()))
                           == 1;
    EVP_MD_CTX_free(ctx);
    EVP_PKEY_free(key);
    return ok;
}

bool audienceMatches(const QJsonValue &audience, const QString &clientId)
{
    if (audience.isString())
        return audience.toString() == clientId;
    for (const auto &value : audience.toArray()) {
        if (value.toString() == clientId)
            return true;
    }
    return false;
}

QString diagnosticId(const QString &value)
{
    static const QRegularExpression allowed(QStringLiteral("\\A[A-Za-z0-9_-]{1,128}\\z"));
    return allowed.match(value).hasMatch() ? value : QString();
}

QString requestFailure(const QString &operation, QNetworkReply *reply, const QByteArray &body,
                       const QJsonObject &streamError = {})
{
    QString message = operation;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status >= 400)
        message += QStringLiteral(" (HTTP %1)").arg(status);
    else if (reply->error() != QNetworkReply::NoError)
        message += QStringLiteral(" (network error %1)").arg(int(reply->error()));

    const auto response = QJsonDocument::fromJson(body).object();
    const auto error = streamError.isEmpty() ? response.value(QStringLiteral("error")).toObject() : streamError;
    QString code = error.value(QStringLiteral("code")).toString();
    if (code.isEmpty())
        code = response.value(QStringLiteral("error")).toString();
    if (const QString identifier = diagnosticId(code); !identifier.isEmpty())
        message += QStringLiteral(" [%1]").arg(identifier);
    if (const QString param = diagnosticId(error.value(QStringLiteral("param")).toString()); !param.isEmpty())
        message += QStringLiteral(" (parameter %1)").arg(param);
    if (const QString id = diagnosticId(QString::fromLatin1(reply->rawHeader("x-request-id"))); !id.isEmpty())
        message += QStringLiteral(" — request %1").arg(id);
    return message;
}

void sendCallbackPage(QTcpSocket *socket, const QByteArray &status, const QByteArray &message)
{
    socket->write("HTTP/1.1 " + status + "\r\nContent-Type: text/html; charset=utf-8\r\n"
                  "Content-Security-Policy: default-src 'none'; img-src data:; style-src 'unsafe-inline'; "
                  "base-uri 'none'; frame-ancestors 'none'; form-action 'none'\r\n"
                  "X-Content-Type-Options: nosniff\r\n"
                  "Cache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nConnection: close\r\nContent-Length: "
                  + QByteArray::number(message.size()) + "\r\n\r\n" + message);
    socket->disconnectFromHost();
}

}  // namespace

ChatGptAuth::ChatGptAuth(QObject *parent)
    : QObject(parent)
{
    server_.setProxy(QNetworkProxy::NoProxy);
    connect(this, &ChatGptAuth::signInFailed, this, [this] {
        pendingNonce_.clear();
        finishBrowser(BrowserResult::Failed);
    });
    callbackTimeout_.setSingleShot(true);
    connect(&callbackTimeout_, &QTimer::timeout, this, [this] {
        const bool verifying = pendingState_.isEmpty();
        server_.close();
        pendingState_.clear();
        emit signInFailed(verifying ? QStringLiteral("ChatGPT sign-in verification timed out. Please try again.")
                                    : QStringLiteral("The browser did not return to Superday. Retry sign-in with the app open."));
    });
    connect(&server_, &QTcpServer::newConnection, this, [this] {
        auto *socket = server_.nextPendingConnection();
        if (!socket)
            return;
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        socket->setReadBufferSize(16384);
        QTimer::singleShot(10000, socket, [this, socket] {
            if (callbackSocket_ != socket && socket->state() == QAbstractSocket::ConnectedState)
                socket->abort();
        });
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
            if (callbackSocket_ == socket)
                return;
            constexpr qint64 maxHeaderBytes = 16384;
            const auto request = socket->peek(maxHeaderBytes);
            if (!request.contains("\r\n\r\n")) {
                if (request.size() >= maxHeaderBytes)
                    sendCallbackPage(socket, "400 Bad Request", "Incomplete browser request.");
                return;
            }
            socket->readAll();
            const auto requestLine = request.left(request.indexOf("\r\n")).split(' ');
            const auto url = QUrl::fromEncoded(requestLine.value(1), QUrl::StrictMode);
            if (requestLine.value(0) != "GET" || !url.isRelative() || url.path() != QStringLiteral("/auth/callback")) {
                sendCallbackPage(socket, "404 Not Found", "This address is not the ChatGPT sign-in callback.");
                return;
            }
            const QUrlQuery query(url);
            if (pendingState_.isEmpty() || query.queryItemValue(QStringLiteral("state")) != pendingState_) {
                sendCallbackPage(socket, "400 Bad Request", "This callback did not match the active sign-in attempt.");
                return;
            }

            pendingState_.clear();
            server_.close();
            callbackTimeout_.stop();
            const auto error = query.queryItemValue(QStringLiteral("error"));
            if (!error.isEmpty()) {
                callbackSocket_ = socket;
                if (error == QStringLiteral("access_denied"))
                    finishBrowser(BrowserResult::Cancelled);
                emit signInFailed(error == QStringLiteral("access_denied")
                                      ? QStringLiteral("ChatGPT authorization was declined or cancelled.")
                                      : QStringLiteral("ChatGPT authorization did not complete."));
                return;
            }
            const QString code = query.queryItemValue(QStringLiteral("code"), QUrl::FullyDecoded);
            if (code.isEmpty()) {
                sendCallbackPage(socket, "400 Bad Request", "ChatGPT did not return an authorization code.");
                emit signInFailed(QStringLiteral("ChatGPT did not return an authorization code."));
                return;
            }
            // A code is not a verified login. Keep this one response pending
            // while the token exchange and identity checks complete.
            callbackSocket_ = socket;
            callbackTimeout_.start(90000);
            exchangeCode(code, query.queryItemValue(QStringLiteral("client_id")));
        });
    });
}

void ChatGptAuth::finishBrowser(BrowserResult result)
{
    callbackTimeout_.stop();
    auto *socket = callbackSocket_.data();
    callbackSocket_.clear();
    if (!socket || socket->state() != QAbstractSocket::ConnectedState)
        return;

    // Only local assets and fixed strings go into this page. Never echo
    // authorization parameters, account details or provider error messages.
    const bool success = result == BrowserResult::Connected;
    const bool cancelled = result == BrowserResult::Cancelled;
    const QByteArray title = success ? "ChatGPT connected" : cancelled ? "Sign-in canceled" : "Sign-in failed";
    const QByteArray message = success ? "You can close this tab and return to Superday."
                                       : "Return to Superday to try connecting ChatGPT again.";
    QFile html(QStringLiteral(":/chatgpt-result.html"));
    QFile logo(QStringLiteral(":/superday.png"));
    if (!html.open(QIODevice::ReadOnly) || !logo.open(QIODevice::ReadOnly)) {
        sendCallbackPage(socket, "200 OK", title + ". " + message);
        return;
    }
    auto page = html.readAll();
    page.replace("{{title}}", title).replace("{{message}}", message)
        .replace("{{tone}}", success ? "success" : "warning")
        .replace("{{symbol}}", success ? "M5 12l4 4L19 6" : "M6 6l12 12M6 18L18 6")
        .replace("{{logo}}", logo.readAll().toBase64());
    sendCallbackPage(socket, "200 OK", page);
}

void ChatGptAuth::setHostId(const QString &hostId)
{
    hostId_ = hostId.trimmed();
}

void ChatGptAuth::restore(const QByteArray &storedJson)
{
    const auto obj = QJsonDocument::fromJson(storedJson).object();
    if (obj.isEmpty())
        return;
    accessToken_ = obj.value(QStringLiteral("access_token")).toString();
    refreshToken_ = obj.value(QStringLiteral("refresh_token")).toString();
    idToken_ = obj.value(QStringLiteral("id_token")).toString();
    account_.clientId = obj.value(QStringLiteral("client_id")).toString();
    account_.email = obj.value(QStringLiteral("email")).toString();
    account_.subject = obj.value(QStringLiteral("subject")).toString();
    account_.signedIn = !account_.subject.isEmpty() && !accessToken_.isEmpty();
    // A restored backup may have a new database. A dynamic registration
    // belongs to its original host ID, saved in the same workspace credential.
    const auto savedHost = obj.value("ext_agent_host_id").toString();
    if (account_.signedIn && savedHost.startsWith("urn:uuid:") && !QUuid(savedHost.mid(9)).isNull())
        hostId_ = savedHost;
    account_.scopes.clear();
    for (const auto &scope : obj.value(QStringLiteral("scopes")).toArray())
        account_.scopes.push_back(scope.toString());
    account_.inferenceAllowed = account_.scopes.contains(QStringLiteral("chatgpt.tokens.use.direct"));
    accessExpires_ = QDateTime::fromString(obj.value(QStringLiteral("expires_at")).toString(), Qt::ISODate);
    emit accountChanged();
}

QByteArray ChatGptAuth::credentialJson() const
{
    QJsonArray scopes;
    for (const auto &scope : account_.scopes)
        scopes.push_back(scope);
    const QJsonObject obj{
        {QStringLiteral("email"), account_.email},
        {QStringLiteral("subject"), account_.subject},
        {QStringLiteral("client_id"), account_.clientId},
        {QStringLiteral("ext_agent_host_id"), hostId_},
        {QStringLiteral("id_token"), idToken_},
        {QStringLiteral("access_token"), accessToken_},
        {QStringLiteral("refresh_token"), refreshToken_},
        {QStringLiteral("scopes"), scopes},
        {QStringLiteral("expires_at"), accessExpires_.toUTC().toString(Qt::ISODate)},
    };
    return QJsonDocument(obj).toJson(QJsonDocument::Compact);
}

void ChatGptAuth::disconnectAccount()
{
    server_.close();
    finishBrowser(BrowserResult::Cancelled);
    pendingState_.clear();
    pendingNonce_.clear();
    accessToken_.clear();
    refreshToken_.clear();
    idToken_.clear();
    account_ = {};
    emit credentialBlobChanged(QByteArray());
    emit accountChanged();
}

void ChatGptAuth::startSignIn()
{
    if (hostId_.isEmpty()) {
        emit signInFailed(QStringLiteral("A host identifier is required before sign-in."));
        return;
    }
    beginAuthorization(account_.clientId.isEmpty());
}

void ChatGptAuth::beginAuthorization(bool freshRegistration)
{
    server_.close();
    finishBrowser(BrowserResult::Cancelled);
    pendingState_.clear();
    pendingNonce_.clear();
    if (!server_.listen(QHostAddress::LocalHost, 0)) {
        emit signInFailed(QStringLiteral("Could not open the local sign-in callback."));
        return;
    }
    pendingState_ = base64Url(randomBytes(24));
    pendingNonce_ = base64Url(randomBytes(24));
    pendingVerifier_ = base64Url(randomBytes(32));
    const QByteArray challenge = QCryptographicHash::hash(pendingVerifier_.toUtf8(), QCryptographicHash::Sha256);
    pendingRedirect_ = QStringLiteral("http://127.0.0.1:%1/auth/callback").arg(server_.serverPort());
    pendingClientId_ = freshRegistration ? QStringLiteral("dynamic_agent_client") : account_.clientId;
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("client_id"), pendingClientId_);
    query.addQueryItem(QStringLiteral("ext_agent_host_id"), hostId_);
    if (freshRegistration)
        query.addQueryItem(QStringLiteral("agent_name_hint"), QStringLiteral("Superday"));
    query.addQueryItem(QStringLiteral("response_type"), QStringLiteral("code"));
    query.addQueryItem(QStringLiteral("redirect_uri"), pendingRedirect_);
    query.addQueryItem(QStringLiteral("scope"),
                       QStringLiteral("openid profile email offline_access resource.invoke chatgpt.tokens.use.direct"));
    query.addQueryItem(QStringLiteral("resource"), QStringLiteral("https://api.openai.com/v1"));
    query.addQueryItem(QStringLiteral("state"), pendingState_);
    query.addQueryItem(QStringLiteral("nonce"), pendingNonce_);
    query.addQueryItem(QStringLiteral("code_challenge_method"), QStringLiteral("S256"));
    query.addQueryItem(QStringLiteral("code_challenge"), base64Url(challenge));
    if (!freshRegistration && !idToken_.isEmpty())
        query.addQueryItem(QStringLiteral("id_token_hint"), idToken_);
    QUrl authorize(QStringLiteral("https://auth.openai.com/api/accounts/authorize"));
    authorize.setQuery(query);
    callbackTimeout_.start(5 * 60 * 1000);
    emit browserAuthorizationRequested(authorize);
}

void ChatGptAuth::exchangeCode(const QString &code, const QString &callbackClientId)
{
    QString clientId = pendingClientId_;
    if (pendingClientId_ == QStringLiteral("dynamic_agent_client")) {
        if (callbackClientId.isEmpty() || callbackClientId == QStringLiteral("dynamic_agent_client")) {
            emit signInFailed(QStringLiteral("Registration did not return an issued client id."));
            return;
        }
        clientId = callbackClientId;
    } else if (!callbackClientId.isEmpty() && callbackClientId != pendingClientId_) {
        emit signInFailed(QStringLiteral("The returned client id does not match this ChatGPT registration."));
        return;
    }
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("authorization_code"));
    form.addQueryItem(QStringLiteral("code"), code);
    form.addQueryItem(QStringLiteral("redirect_uri"), pendingRedirect_);
    form.addQueryItem(QStringLiteral("client_id"), clientId);
    form.addQueryItem(QStringLiteral("code_verifier"), pendingVerifier_);
    form.addQueryItem(QStringLiteral("resource"), QStringLiteral("https://api.openai.com/v1"));
    QNetworkRequest request(QUrl(QStringLiteral("https://auth.openai.com/api/accounts/oauth/token")));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
    request.setTransferTimeout(30000);
    auto *reply = network_.post(request, form.query(QUrl::FullyEncoded).toUtf8());
    const QString nonce = pendingNonce_;
    connect(reply, &QNetworkReply::finished, this, [this, reply, nonce, clientId] {
        const auto body = reply->readAll();
        const bool failed = reply->error() != QNetworkReply::NoError;
        reply->deleteLater();
        if (nonce != pendingNonce_)
            return;
        if (failed) {
            emit signInFailed(requestFailure(QStringLiteral("ChatGPT token exchange failed"), reply, body));
            return;
        }
        const auto token = QJsonDocument::fromJson(body).object();
        acceptTokenResponse(token, nonce, clientId);
    });
}

void ChatGptAuth::acceptTokenResponse(const QJsonObject &token, const QString &nonce, const QString &clientId)
{
    const QString idToken = token.value(QStringLiteral("id_token")).toString();
    const auto parts = idToken.split(QLatin1Char('.'));
    if (parts.size() != 3 || token.value(QStringLiteral("access_token")).toString().isEmpty()) {
        emit signInFailed(QStringLiteral("ChatGPT did not return a usable identity token."));
        return;
    }
    const auto header = QJsonDocument::fromJson(fromBase64Url(parts.at(0))).object();
    const auto payload = QJsonDocument::fromJson(fromBase64Url(parts.at(1))).object();
    if (header.value(QStringLiteral("alg")).toString() != QStringLiteral("RS256")) {
        emit signInFailed(QStringLiteral("The identity token does not use RS256."));
        return;
    }
    if (payload.value(QStringLiteral("iss")).toString() != QStringLiteral("https://auth.openai.com")) {
        emit signInFailed(QStringLiteral("The identity token issuer was not OpenAI."));
        return;
    }
    if (!audienceMatches(payload.value(QStringLiteral("aud")), clientId)) {
        emit signInFailed(QStringLiteral("The identity token audience does not match the issued client."));
        return;
    }
    if (!nonce.isEmpty() && payload.value(QStringLiteral("nonce")).toString() != nonce) {
        emit signInFailed(QStringLiteral("The identity token nonce did not match this sign-in."));
        return;
    }
    const qint64 expiry = payload.value(QStringLiteral("exp")).toVariant().toLongLong();
    if (expiry <= QDateTime::currentSecsSinceEpoch()) {
        emit signInFailed(QStringLiteral("The identity token is expired."));
        return;
    }
    const QString kid = header.value(QStringLiteral("kid")).toString();
    const QByteArray signingInput = (parts.at(0) + QLatin1Char('.') + parts.at(1)).toUtf8();
    const QByteArray signature = fromBase64Url(parts.at(2));
    QNetworkRequest discoveryRequest(QUrl(QStringLiteral("https://auth.openai.com/.well-known/openid-configuration")));
    discoveryRequest.setTransferTimeout(30000);
    auto *jwksReply = network_.get(discoveryRequest);
    connect(jwksReply, &QNetworkReply::finished, this, [=, this] {
        const auto discovery = QJsonDocument::fromJson(jwksReply->readAll()).object();
        jwksReply->deleteLater();
        if (nonce != pendingNonce_)
            return;
        const QString jwksUrl = discovery.value(QStringLiteral("jwks_uri")).toString();
        if (jwksUrl.isEmpty()) {
            emit signInFailed(QStringLiteral("OpenAI did not publish a signing-key address."));
            return;
        }
        QNetworkRequest keysRequest{QUrl(jwksUrl)};
        keysRequest.setTransferTimeout(30000);
        auto *keysReply = network_.get(keysRequest);
        connect(keysReply, &QNetworkReply::finished, this, [=, this] {
            const auto keys = QJsonDocument::fromJson(keysReply->readAll()).object().value(QStringLiteral("keys")).toArray();
            keysReply->deleteLater();
            if (nonce != pendingNonce_)
                return;
            QByteArray modulus;
            QByteArray exponent;
            for (const auto &value : keys) {
                const auto key = value.toObject();
                if (key.value(QStringLiteral("kid")).toString() == kid) {
                    modulus = fromBase64Url(key.value(QStringLiteral("n")).toString());
                    exponent = fromBase64Url(key.value(QStringLiteral("e")).toString());
                    break;
                }
            }
            if (modulus.isEmpty() || !verifyRs256(signingInput, signature, modulus, exponent)) {
                emit signInFailed(QStringLiteral("The identity token signature could not be verified."));
                return;
            }
            const QString subject = payload.value(QStringLiteral("sub")).toString();
            if (subject.isEmpty()) {
                emit signInFailed(QStringLiteral("ChatGPT did not identify the signed-in account."));
                return;
            }
            if (!account_.subject.isEmpty() && account_.subject != subject) {
                emit signInFailed(QStringLiteral("This sign-in belongs to a different ChatGPT account."));
                return;
            }
            account_.subject = subject;
            account_.email = payload.value(QStringLiteral("email")).toString();
            account_.clientId = clientId;
            account_.signedIn = true;
            accessToken_ = token.value(QStringLiteral("access_token")).toString();
            refreshToken_ = token.value(QStringLiteral("refresh_token")).toString();
            idToken_ = idToken;
            const int expiresIn = token.value(QStringLiteral("expires_in")).toInt(3600);
            accessExpires_ = QDateTime::currentDateTimeUtc().addSecs(qMax(30, expiresIn - 60));
            account_.scopes = token.value(QStringLiteral("scope")).toString().split(QLatin1Char(' '), Qt::SkipEmptyParts);
            account_.inferenceAllowed = account_.scopes.contains(QStringLiteral("chatgpt.tokens.use.direct"));
            if (!account_.inferenceAllowed)
                account_.error = QStringLiteral("Signed in, but ChatGPT plan inference is not granted.");
            else
                account_.error.clear();
            pendingNonce_.clear();
            emit credentialBlobChanged(credentialJson());
            finishBrowser(BrowserResult::Connected);
            emit accountChanged();
        });
    });
}

void ChatGptAuth::refresh(const std::function<void(bool, QString)> &done)
{
    if (refreshToken_.isEmpty() || account_.clientId.isEmpty()) {
        done(false, QStringLiteral("ChatGPT needs to be connected again."));
        return;
    }
    refreshWaiters_.append(done);
    if (refreshWaiters_.size() > 1)
        return;
    const QString usedRefreshToken = refreshToken_;
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("refresh_token"));
    form.addQueryItem(QStringLiteral("refresh_token"), refreshToken_);
    form.addQueryItem(QStringLiteral("client_id"), account_.clientId);
    form.addQueryItem(QStringLiteral("resource"), QStringLiteral("https://api.openai.com/v1"));
    QNetworkRequest request(QUrl(QStringLiteral("https://auth.openai.com/api/accounts/oauth/token")));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
    request.setTransferTimeout(12000);
    auto *reply = network_.post(request, form.query(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply, usedRefreshToken] {
        const auto body = reply->readAll();
        const bool failed = reply->error() != QNetworkReply::NoError;
        reply->deleteLater();
        const auto waiters = std::exchange(refreshWaiters_, {});
        const auto finish = [&waiters](bool ok, const QString &error) {
            for (const auto &waiter : waiters)
                waiter(ok, error);
        };
        if (refreshToken_ != usedRefreshToken) {
            finish(false, QStringLiteral("The ChatGPT connection changed. Retry the request."));
            return;
        }
        if (failed) {
            finish(false, requestFailure(QStringLiteral("The ChatGPT session could not be renewed"), reply, body));
            return;
        }
        const auto token = QJsonDocument::fromJson(body).object();
        const auto renewedAccess = token.value(QStringLiteral("access_token")).toString();
        if (renewedAccess.isEmpty()) {
            finish(false, QStringLiteral("Renewal did not return an access token."));
            return;
        }
        accessToken_ = renewedAccess;
        if (!token.value(QStringLiteral("refresh_token")).toString().isEmpty())
            refreshToken_ = token.value(QStringLiteral("refresh_token")).toString();
        if (token.contains(QStringLiteral("id_token")))
            idToken_ = token.value(QStringLiteral("id_token")).toString();
        if (token.contains(QStringLiteral("scope"))) {
            account_.scopes = token.value(QStringLiteral("scope")).toString().split(QLatin1Char(' '), Qt::SkipEmptyParts);
            account_.inferenceAllowed = account_.scopes.contains(QStringLiteral("chatgpt.tokens.use.direct"));
        }
        accessExpires_ = QDateTime::currentDateTimeUtc().addSecs(qMax(30, token.value(QStringLiteral("expires_in")).toInt(3600) - 60));
        emit credentialBlobChanged(credentialJson());
        emit accountChanged();
        if (!account_.inferenceAllowed)
            finish(false, QStringLiteral("The renewed connection does not grant ChatGPT plan usage."));
        else
            finish(true, {});
    });
}

void ChatGptAuth::ensureAccess(const std::function<void(bool, QString)> &done)
{
    if (!account_.signedIn) {
        done(false, QStringLiteral("Sign in with ChatGPT first."));
        return;
    }
    if (!account_.inferenceAllowed) {
        done(false, QStringLiteral("This ChatGPT account has not granted plan inference."));
        return;
    }
    if (accessExpires_.isValid() && accessExpires_ < QDateTime::currentDateTimeUtc())
        refresh(done);
    else
        done(true, {});
}

QString ChatGptAuth::quickModel(const Models &models)
{
    // Only pick IDs actually returned by this account. Break ties in service order.
    const auto rank = [](const QString &name) {
        static const QRegularExpression separator(QStringLiteral("[^a-z0-9]+"));
        const auto words = name.toLower().split(separator, Qt::SkipEmptyParts);
        if (words.contains("pro") || words.contains("thinking") || words.contains("astra"))
            return 6;
        if (words.contains("luna")) return 0;
        if (words.contains("nano")) return 1;
        if (words.contains("mini") || words.contains("instant") || words.contains("fast")) return 2;
        if (words.contains("terra")) return 3;
        if (words.contains("sol")) return 4;
        return 5;
    };
    QString best;
    int bestRank = 7;
    for (const auto &[slug, label] : models) {
        if (slug.trimmed().isEmpty())
            continue;
        const int score = rank(slug + QLatin1Char(' ') + label);
        if (score < bestRank) {
            bestRank = score;
            best = slug;
        }
    }
    return best;
}

void ChatGptAuth::listModels(const std::function<void(Models, QString)> &done)
{
    listModelsAttempt(done, true);
}

void ChatGptAuth::listModelsAttempt(const std::function<void(Models, QString)> &done, bool retry)
{
    const auto subject = account_.subject;
    ensureAccess([this, done, subject, retry](bool ok, const QString &error) {
        if (!ok) {
            done({}, error);
            return;
        }
        if (account_.subject != subject) {
            done({}, QStringLiteral("ChatGPT account changed."));
            return;
        }
        QNetworkRequest request(QUrl(QStringLiteral("https://api.openai.com/v1/models")));
        request.setRawHeader("Authorization", QByteArray("Bearer ") + accessToken_.toUtf8());
        request.setTransferTimeout(30000);
        auto *reply = network_.get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply, done, retry, subject, sentToken = accessToken_] {
            const auto body = reply->readAll();
            const bool failed = reply->error() != QNetworkReply::NoError;
            reply->deleteLater();
            if (account_.subject != subject) {
                done({}, QStringLiteral("ChatGPT account changed."));
                return;
            }
            if (retry && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 401) {
                if (sentToken == accessToken_)
                    accessExpires_ = QDateTime::currentDateTimeUtc().addSecs(-1);
                listModelsAttempt(done, false);
                return;
            }
            if (failed) {
                done({}, requestFailure(QStringLiteral("ChatGPT model discovery failed"), reply, body));
                return;
            }
            QList<QPair<QString, QString>> models;
            const auto obj = QJsonDocument::fromJson(body).object();
            for (const auto &value : obj.value(QStringLiteral("models")).toArray()) {
                const auto model = value.toObject();
                if (model.value(QStringLiteral("visibility")).toString() != QStringLiteral("list"))
                    continue;
                const auto slug = model.value(QStringLiteral("slug")).toString().trimmed();
                const auto name = model.value(QStringLiteral("display_name")).toString().trimmed();
                if (!slug.isEmpty())
                    models.push_back({slug, name.isEmpty() ? slug : name});
            }
            if (models.isEmpty())
                done({}, QStringLiteral("No ChatGPT models were listed for this account."));
            else
                done(models, {});
        });
    });
}

void ChatGptAuth::infer(const QString &model, const QString &instructions, const QString &user,
                        const std::function<void(const QString &chunk)> &onChunk,
                        const std::function<void(bool, QString, QString)> &done, InferenceMode mode,
                        const std::function<bool()> &stillCurrent)
{
    inferAttempt(model, instructions, user, onChunk, done, mode, stillCurrent, true);
}

void ChatGptAuth::cancelDebrief()
{
    if (debriefReply_ && debriefReply_->isRunning())
        debriefReply_->abort();
    debriefReply_.clear();
}

void ChatGptAuth::inferAttempt(const QString &model, const QString &instructions, const QString &user,
                               const std::function<void(const QString &)> &onChunk,
                               const std::function<void(bool, QString, QString)> &done, InferenceMode mode,
                               const std::function<bool()> &stillCurrent, bool canRetry)
{
    const auto subject = account_.subject;
    ensureAccess([=, this](bool ok, const QString &error) {
        if (subject != account_.subject || (stillCurrent && !stillCurrent())) {
            done(false, {}, QStringLiteral("ChatGPT request superseded."));
            return;
        }
        if (!ok) {
            done(false, {}, error);
            return;
        }
        if (model.trimmed().isEmpty()) {
            done(false, {}, QStringLiteral("Refresh the ChatGPT model list and select a model first."));
            return;
        }
        QJsonObject body{
            {QStringLiteral("model"), model},
            {QStringLiteral("store"), false},
            {QStringLiteral("stream"), true},
            {QStringLiteral("instructions"), instructions},
            {QStringLiteral("input"), QJsonArray{QJsonObject{{QStringLiteral("role"), QStringLiteral("user")},
                                                            {QStringLiteral("content"), user}}}},
        };
        static const QStringList effortModels{QStringLiteral("gpt-6.2-sol"), QStringLiteral("gpt-6.2-astra"),
                                              QStringLiteral("gpt-6.1-sol"), QStringLiteral("gpt-6.1-terra"),
                                              QStringLiteral("gpt-6-luna")};
        if (mode != InferenceMode::Standard && effortModels.contains(model))
            body.insert(QStringLiteral("reasoning"), QJsonObject{
                {QStringLiteral("effort"), mode == InferenceMode::Live ? QStringLiteral("low") : QStringLiteral("high")},
            });
        QNetworkRequest request(QUrl(QStringLiteral("https://api.openai.com/v1/responses")));
        request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        request.setRawHeader("Authorization", QByteArray("Bearer ") + accessToken_.toUtf8());
        request.setTransferTimeout(mode == InferenceMode::Draft || mode == InferenceMode::Debrief ? 120000 : 60000);
        if (mode == InferenceMode::Debrief)
            request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        auto *reply = network_.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
        if (mode == InferenceMode::Debrief)
            debriefReply_ = reply;
        struct Stream {
            QByteArray buffer;
            QString text;
            QString failure;
            QJsonObject error;
            bool completed = false;
            bool timedOut = false;
        };
        const auto stream = std::make_shared<Stream>();
        if (mode != InferenceMode::Standard) {
            const int deadline = mode == InferenceMode::Live ? 20000 : 150000;
            QTimer::singleShot(deadline, reply, [reply, stream] {
                if (!reply->isFinished()) {
                    stream->timedOut = true;
                    reply->abort();
                }
            });
        }
        const auto readStream = [reply, stream, onChunk](bool finalRead) {
            if (reply->isOpen())
                stream->buffer.append(reply->readAll());
            if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() >= 400)
                return;
            if (finalRead && !stream->buffer.isEmpty() && !stream->buffer.endsWith('\n'))
                stream->buffer.append('\n');
            qsizetype newline;
            while ((newline = stream->buffer.indexOf('\n')) >= 0) {
                const auto line = stream->buffer.left(newline);
                stream->buffer.remove(0, newline + 1);
                if (!line.startsWith("data:"))
                    continue;
                const auto event = QJsonDocument::fromJson(line.mid(5).trimmed()).object();
                const QString type = event.value(QStringLiteral("type")).toString();
                if (type == QStringLiteral("response.output_text.delta")) {
                    const QString delta = event.value(QStringLiteral("delta")).toString();
                    stream->text.append(delta);
                    if (onChunk)
                        onChunk(delta);
                } else if (type == QStringLiteral("response.completed")) {
                    stream->completed = true;
                    QString completedText;
                    const auto output = event.value(QStringLiteral("response")).toObject().value(QStringLiteral("output")).toArray();
                    for (const auto &item : output) {
                        for (const auto &content : item.toObject().value(QStringLiteral("content")).toArray()) {
                            const auto part = content.toObject();
                            if (part.value(QStringLiteral("type")).toString() == QStringLiteral("output_text"))
                                completedText += part.value(QStringLiteral("text")).toString();
                        }
                    }
                    if (!completedText.isEmpty())
                        stream->text = completedText;
                } else if (type == QStringLiteral("response.failed") || type == QStringLiteral("response.incomplete")
                           || type == QStringLiteral("error")) {
                    stream->failure = type;
                    stream->error = type == QStringLiteral("error")
                                        ? event
                                        : event.value(QStringLiteral("response")).toObject().value(QStringLiteral("error")).toObject();
                }
            }
        };
        connect(reply, &QNetworkReply::readyRead, this, [readStream] { readStream(false); });
        connect(reply, &QNetworkReply::finished, this, [=, this, sentToken = accessToken_] {
            readStream(true);
            reply->deleteLater();
            if (stream->timedOut) {
                done(false, stream->text, mode == InferenceMode::Live
                         ? QStringLiteral("ChatGPT took too long to finish the live answer.")
                         : QStringLiteral("ChatGPT took too long to finish the draft."));
                return;
            }
            // Server expiry can precede the local clock. Never replay partial output.
            if (canRetry && stream->text.isEmpty()
                && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 401
                && account_.signedIn && account_.subject == subject && (!stillCurrent || stillCurrent())) {
                // Another in-flight request may already have renewed this account.
                if (sentToken == accessToken_)
                    accessExpires_ = QDateTime::currentDateTimeUtc().addSecs(-1);
                inferAttempt(model, instructions, user, onChunk, done, mode, stillCurrent, false);
                return;
            }
            if (reply->error() != QNetworkReply::NoError) {
                done(false, stream->text, requestFailure(QStringLiteral("ChatGPT inference failed"), reply, stream->buffer));
                return;
            }
            if (!stream->failure.isEmpty()) {
                done(false, stream->text,
                     requestFailure(QStringLiteral("ChatGPT ended the response with %1").arg(stream->failure),
                                    reply, {}, stream->error));
                return;
            }
            if (!stream->completed) {
                done(false, stream->text, QStringLiteral("ChatGPT ended the stream before response.completed."));
                return;
            }
            if (stream->text.trimmed().isEmpty()) {
                done(false, {}, QStringLiteral("ChatGPT completed the request without returning answer text."));
                return;
            }
            done(true, stream->text, {});
        });
    });
}

}  // namespace ic
