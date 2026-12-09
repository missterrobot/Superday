#include "ai/ChatGptAuth.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QRandomGenerator>
#include <QTcpSocket>
#include <QUrlQuery>

#include <openssl/bn.h>
#include <openssl/evp.h>
#include <openssl/rsa.h>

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

}  // namespace

ChatGptAuth::ChatGptAuth(QObject *parent)
    : QObject(parent)
{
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
        query.addQueryItem(QStringLiteral("agent_name_hint"), QStringLiteral("Interview Copilot"));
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
    connect(&server_, &QTcpServer::newConnection, this, [this] {
        QTcpSocket *socket = server_.nextPendingConnection();
        if (!socket)
            return;
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
            const QString request = QString::fromUtf8(socket->readAll());
            const QString path = request.section(QLatin1Char(' '), 1, 1);
            const QUrl url(QStringLiteral("http://127.0.0.1") + path);
            const QUrlQuery query(url);
            const QByteArray page =
                "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\n\r\n"
                "<html><body><p>Interview Copilot received the ChatGPT sign-in. You can close this tab.</p></body></html>";
            socket->write(page);
            socket->disconnectFromHost();
            socket->deleteLater();
            server_.close();
            if (query.queryItemValue(QStringLiteral("state")) != pendingState_) {
                emit signInFailed(QStringLiteral("The sign-in response did not match this attempt."));
                return;
            }
            if (query.queryItemValue(QStringLiteral("error")) == QStringLiteral("access_denied")) {
                emit signInFailed(QStringLiteral("ChatGPT sign-in was cancelled or ChatGPT plan use was not enabled."));
                return;
            }
            const QString code = query.queryItemValue(QStringLiteral("code"));
            if (code.isEmpty()) {
                emit signInFailed(QStringLiteral("ChatGPT did not return an authorization code."));
                return;
            }
            exchangeCode(code, query.queryItemValue(QStringLiteral("client_id")));
        });
    }, Qt::SingleShotConnection);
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
    auto *reply = network_.post(request, form.query(QUrl::FullyEncoded).toUtf8());
    const QString nonce = pendingNonce_;
    connect(reply, &QNetworkReply::finished, this, [this, reply, nonce, clientId] {
        const auto body = reply->readAll();
        const bool failed = reply->error() != QNetworkReply::NoError;
        reply->deleteLater();
        if (failed) {
            emit signInFailed(QStringLiteral("ChatGPT token exchange failed."));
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
    if (parts.size() < 3) {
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
    if (expiry > 0 && expiry < QDateTime::currentSecsSinceEpoch()) {
        emit signInFailed(QStringLiteral("The identity token is expired."));
        return;
    }
    const QString kid = header.value(QStringLiteral("kid")).toString();
    const QByteArray signingInput = (parts.at(0) + QLatin1Char('.') + parts.at(1)).toUtf8();
    const QByteArray signature = fromBase64Url(parts.at(2));
    auto *jwksReply = network_.get(QNetworkRequest(QUrl(QStringLiteral("https://auth.openai.com/.well-known/openid-configuration"))));
    connect(jwksReply, &QNetworkReply::finished, this, [=, this] {
        const auto discovery = QJsonDocument::fromJson(jwksReply->readAll()).object();
        jwksReply->deleteLater();
        const QString jwksUrl = discovery.value(QStringLiteral("jwks_uri")).toString();
        if (jwksUrl.isEmpty()) {
            emit signInFailed(QStringLiteral("OpenAI did not publish a signing-key address."));
            return;
        }
        auto *keysReply = network_.get(QNetworkRequest(QUrl(jwksUrl)));
        connect(keysReply, &QNetworkReply::finished, this, [=, this] {
            const auto keys = QJsonDocument::fromJson(keysReply->readAll()).object().value(QStringLiteral("keys")).toArray();
            keysReply->deleteLater();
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
            emit credentialBlobChanged(credentialJson());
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
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("refresh_token"));
    form.addQueryItem(QStringLiteral("refresh_token"), refreshToken_);
    form.addQueryItem(QStringLiteral("client_id"), account_.clientId);
    form.addQueryItem(QStringLiteral("resource"), QStringLiteral("https://api.openai.com/v1"));
    QNetworkRequest request(QUrl(QStringLiteral("https://auth.openai.com/api/accounts/oauth/token")));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
    auto *reply = network_.post(request, form.query(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply, done] {
        const auto body = reply->readAll();
        const bool failed = reply->error() != QNetworkReply::NoError;
        reply->deleteLater();
        if (failed) {
            done(false, QStringLiteral("The ChatGPT session could not be renewed."));
            return;
        }
        const auto token = QJsonDocument::fromJson(body).object();
        accessToken_ = token.value(QStringLiteral("access_token")).toString();
        if (token.contains(QStringLiteral("refresh_token")))
            refreshToken_ = token.value(QStringLiteral("refresh_token")).toString();
        if (token.contains(QStringLiteral("id_token")))
            idToken_ = token.value(QStringLiteral("id_token")).toString();
        if (token.contains(QStringLiteral("scope"))) {
            account_.scopes = token.value(QStringLiteral("scope")).toString().split(QLatin1Char(' '), Qt::SkipEmptyParts);
            account_.inferenceAllowed = account_.scopes.contains(QStringLiteral("chatgpt.tokens.use.direct"));
        }
        accessExpires_ = QDateTime::currentDateTimeUtc().addSecs(qMax(30, token.value(QStringLiteral("expires_in")).toInt(3600) - 60));
        emit credentialBlobChanged(credentialJson());
        done(!accessToken_.isEmpty(), accessToken_.isEmpty() ? QStringLiteral("Renewal did not return an access token.") : QString());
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

void ChatGptAuth::listModels(const std::function<void(QList<QPair<QString, QString>>, QString)> &done)
{
    ensureAccess([this, done](bool ok, const QString &error) {
        if (!ok) {
            done({}, error);
            return;
        }
        QNetworkRequest request(QUrl(QStringLiteral("https://api.openai.com/v1/models")));
        request.setRawHeader("Authorization", QByteArray("Bearer ") + accessToken_.toUtf8());
        auto *reply = network_.get(request);
        connect(reply, &QNetworkReply::finished, this, [reply, done] {
            const auto body = reply->readAll();
            const bool failed = reply->error() != QNetworkReply::NoError;
            reply->deleteLater();
            if (failed) {
                done({}, QStringLiteral("ChatGPT model discovery failed."));
                return;
            }
            QList<QPair<QString, QString>> models;
            const auto obj = QJsonDocument::fromJson(body).object();
            for (const auto &value : obj.value(QStringLiteral("models")).toArray()) {
                const auto model = value.toObject();
                if (model.value(QStringLiteral("visibility")).toString() != QStringLiteral("list"))
                    continue;
                models.push_back({model.value(QStringLiteral("slug")).toString(),
                                   model.value(QStringLiteral("display_name")).toString()});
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
                        const std::function<void(bool, QString, QString)> &done)
{
    ensureAccess([this, model, instructions, user, onChunk, done](bool ok, const QString &error) {
        if (!ok) {
            done(false, {}, error);
            return;
        }
        const QJsonObject body{
            {QStringLiteral("model"), model},
            {QStringLiteral("store"), false},
            {QStringLiteral("stream"), true},
            {QStringLiteral("instructions"), instructions},
            {QStringLiteral("input"), QJsonArray{QJsonObject{{QStringLiteral("role"), QStringLiteral("user")},
                                                            {QStringLiteral("content"), user}}}},
        };
        QNetworkRequest request(QUrl(QStringLiteral("https://api.openai.com/v1/responses")));
        request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        request.setRawHeader("Authorization", QByteArray("Bearer ") + accessToken_.toUtf8());
        auto *reply = network_.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
        auto *buffer = new QByteArray;
        auto *text = new QString;
        auto *completed = new bool(false);
        auto *failed = new QString;
        connect(reply, &QNetworkReply::readyRead, this, [=] {
            buffer->append(reply->readAll());
            while (true) {
                const int newline = buffer->indexOf('\n');
                if (newline < 0)
                    break;
                QByteArray line = buffer->left(newline).trimmed();
                buffer->remove(0, newline + 1);
                if (line.startsWith("data:"))
                    line = line.mid(5).trimmed();
                if (line.isEmpty() || line == "[DONE]")
                    continue;
                const auto event = QJsonDocument::fromJson(line).object();
                const QString type = event.value(QStringLiteral("type")).toString();
                if (type == QStringLiteral("response.output_text.delta")) {
                    const QString delta = event.value(QStringLiteral("delta")).toString();
                    text->append(delta);
                    if (onChunk)
                        onChunk(delta);
                } else if (type == QStringLiteral("response.completed")) {
                    *completed = true;
                } else if (type == QStringLiteral("response.failed") || type == QStringLiteral("response.incomplete")
                           || type == QStringLiteral("error")) {
                    *failed = type;
                }
            }
        });
        connect(reply, &QNetworkReply::finished, this, [=] {
            reply->deleteLater();
            const QString output = *text;
            const bool streamCompleted = *completed;
            const QString streamError = *failed;
            delete buffer;
            delete text;
            delete completed;
            delete failed;
            if (reply->error() != QNetworkReply::NoError && reply->error() != QNetworkReply::OperationCanceledError) {
                done(false, output, QStringLiteral("ChatGPT inference failed."));
                return;
            }
            if (!streamError.isEmpty()) {
                done(false, output, QStringLiteral("ChatGPT ended the response with %1.").arg(streamError));
                return;
            }
            if (!streamCompleted) {
                done(false, output, QStringLiteral("ChatGPT ended the stream before response.completed."));
                return;
            }
            done(true, output, {});
        });
    });
}

}  // namespace ic
