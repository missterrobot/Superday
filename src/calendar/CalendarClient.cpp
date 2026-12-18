#include "calendar/CalendarClient.h"
#include "calendar/EventLinks.h"
#include "calendar/ThankYou.h"
#include "security/CredentialStore.h"
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QTimeZone>
#include <QUrlQuery>
#include <algorithm>
#include <openssl/rand.h>

namespace ic
{
namespace
{
const QString scope = "https://www.googleapis.com/auth/calendar.events.owned.readonly";
const QString writeScope = "https://www.googleapis.com/auth/calendar.events.owned";
const QString sendScope = "https://www.googleapis.com/auth/gmail.send";
const QString driveScope = "https://www.googleapis.com/auth/drive.appdata";
const QString superdayClient = "539452296319-1iqt5qeiacq018s2pk1sapcpv2h51g48.apps.googleusercontent.com";
const QString eventsUrl = "https://www.googleapis.com/calendar/v3/calendars/primary/events";
const QString dates = "id,status,start(date,dateTime,timeZone),end(date,dateTime,timeZone),recurringEventId,"
                      "originalStartTime(date,dateTime,timeZone)";
const QString sourceFields = ",summary,htmlLink,source(url),eventType,organizer(email,self)";
QString randomString()
{
    QByteArray raw(32, Qt::Uninitialized);
    if (RAND_bytes(reinterpret_cast<unsigned char *>(raw.data()), raw.size()) != 1)
        return {};
    return QString::fromLatin1(raw.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}
QByteArray form(const QList<QPair<QString, QString>> &pairs)
{
    QByteArrayList result;
    for (const auto &[k, v] : pairs)
        result << QUrl::toPercentEncoding(k) + "=" + QUrl::toPercentEncoding(v);
    return result.join('&');
}
qint64 stamp(const QJsonObject &item)
{
    const auto raw = item["dateTime"].toString();
    if (!raw.contains('T'))
        return 0;
    static const QRegularExpression offset(R"((?:Z|[+-]\d\d:\d\d)$)");
    if (offset.match(raw).hasMatch())
    {
        auto date = QDateTime::fromString(raw, Qt::ISODate);
        return date.isValid() ? date.toSecsSinceEpoch() : 0;
    }
    const QTimeZone zone(item["timeZone"].toString().toUtf8());
    const QDateTime date(QDate::fromString(raw.section('T', 0, 0), Qt::ISODate),
                         QTime::fromString(raw.section('T', 1), Qt::ISODate), zone,
                         QDateTime::TransitionResolution::Reject);
    return zone.isValid() && date.isValid() ? date.toSecsSinceEpoch() : 0;
}
QUrl detail(const QVariantMap &link, const QString &extra = {})
{
    QUrl u(eventsUrl + "/" + QString::fromLatin1(QUrl::toPercentEncoding(link["id"].toString())));
    QUrlQuery q;
    q.addQueryItem("fields", dates + extra);
    u.setQuery(q);
    return u;
}
bool safeId(const QString &s)
{
    static const QRegularExpression id("^[a-zA-Z0-9_-]{1,1500}$");
    return id.match(s).hasMatch();
}
} // namespace
QJsonObject CalendarClient::parseConfig(const QByteArray &file)
{
    const auto obj = QJsonDocument::fromJson(file).object().value("installed").toObject();
    const auto id = obj["client_id"].toString(), secret = obj["client_secret"].toString();
    static const QRegularExpression client("^[a-zA-Z0-9_-]+\\.apps\\.googleusercontent\\.com$");
    if (!client.match(id).hasMatch() || secret.isEmpty() || secret.size() > 512)
        return {};
    // Only import the app identity. No network destination comes from the file.
    return {{"client_id", id}, {"client_secret", secret}};
}
QJsonObject CalendarClient::desktopConfig()
{
    QString id = qEnvironmentVariable("SUPERDAY_GOOGLE_CLIENT_ID");
#ifdef SUPERDAY_GOOGLE_CLIENT_ID
    if (id.isEmpty())
        id = QStringLiteral(SUPERDAY_GOOGLE_CLIENT_ID);
#endif
    const auto local = QJsonDocument::fromJson(CredentialStore::loadNamed("superday.google.client", nullptr).toUtf8()).object();
    if (id.isEmpty())
        id = local["client_id"].toString();
    static const QRegularExpression valid("^[a-zA-Z0-9_-]+\\.apps\\.googleusercontent\\.com$");
    if (!valid.match(id).hasMatch())
        return {};
    QString secret = qEnvironmentVariable("SUPERDAY_GOOGLE_CLIENT_SECRET");
    if (secret.isEmpty() && id == local["client_id"].toString())
        secret = local["client_secret"].toString();
    return {{"client_id", id}, {"client_secret", secret}};
}

QVariantMap CalendarClient::event(const QJsonObject &obj, const QString &email)
{
    const QString id = obj["id"].toString(), status = obj["status"].toString(),
                  series = obj["recurringEventId"].toString();
    const qint64 original = stamp(obj["originalStartTime"].toObject());
    if (!safeId(id) || (!series.isEmpty() && (!safeId(series) || !original)))
        return {};
    QVariantMap row{{"id", id}, {"series", series}, {"original", original}, {"cancelled", status == "cancelled"}};
    if (status == "cancelled")
        return row;
    if (status != "confirmed" && status != "tentative")
        return {};
    const auto start = stamp(obj["start"].toObject()), end = stamp(obj["end"].toObject());
    if (start <= 0 || end <= start)
        return {}; // All-day items have no specific interview slot.
    row["start"] = start;
    row["end"] = end;
    row["title"] = obj["summary"].toString().simplified().left(260);
    row["tentative"] = status == "tentative";
    auto attendees = obj["attendees"].toArray();
    attendees.append(obj["organizer"]);
    QVariantList people;
    QSet<QString> seen{email.trimmed().toCaseFolded()};
    for (const auto &v : attendees)
    {
        const auto p = v.toObject();
        const auto address = p["email"].toString().trimmed();
        if (p["self"].toBool() || p["resource"].toBool() || p["responseStatus"] == "declined" ||
            !address.contains('@') || address.contains(QRegularExpression("\\s")) ||
            seen.contains(address.toCaseFolded()))
            continue;
        seen.insert(address.toCaseFolded());
        people.append(
            QVariantMap{{"name", p["displayName"].toString().simplified().left(160)}, {"email", address}});
    }
    row["people"] = people;
    return row;
}
bool CalendarClient::sameOccurrence(const QVariantMap &link, const QVariantMap &e)
{
    if (!safeId(link["id"].toString()) || link["id"] != e["id"])
        return false;
    if (e["cancelled"].toBool() && e["series"].toString().isEmpty())
        return true;
    return link["series"].toString() == e["series"].toString() &&
           link["original"].toLongLong() == e["original"].toLongLong();
}
CalendarClient::CalendarClient(QNetworkAccessManager *network)
    : network_(network ? network : new QNetworkAccessManager(this))
{
    server_.setProxy(QNetworkProxy::NoProxy);
    timeout_.setSingleShot(true);
    connect(&server_, &QTcpServer::newConnection, this, &CalendarClient::callback);
    connect(&timeout_, &QTimer::timeout, this, [this] { fail("Google sign-in expired. Try again."); });
}
CalendarClient::~CalendarClient()
{
    cancel();
}
void CalendarClient::cancel()
{
    ++serial_;
    server_.close();
    timeout_.stop();
    if (active_)
        active_->abort();
    active_.clear();
    pending_ = {};
    state_.clear();
    verifier_.clear();
    redirect_.clear();
    entries_.clear();
    pages_.clear();
    eventIds_.clear();
}
void CalendarClient::restore(const QJsonObject &credentials)
{
    cancel();
    access_.clear();
    expires_ = 0;
    account_ = credentials;
}
QJsonObject CalendarClient::calendarConnection() const
{
    // The profile only needs a read-only view of the account. It must
    // never receive the sync key or inherit Calendar write or Gmail grants.
    QJsonObject view;
    if (calendarEnabled()) {
        for (const auto *key : {"client_id", "client_secret", "sub", "email", "refresh_token"})
            if (account_.contains(key))
                view.insert(key, account_.value(key));
    }
    return view;
}
void CalendarClient::renewCalendarConnection(const QJsonObject &previous, const QJsonObject &renewed)
{
    // A refresh during Calendar browsing may rotate the shared credential.
    // Discard stale replies if the account or its token has already changed.
    if (!calendarEnabled() || previous != calendarConnection() || renewed.value("sub") != subject()
        || renewed.value("client_id") != account_.value("client_id")
        || renewed.value("refresh_token").toString().isEmpty())
        return;
    if (renewed.value("refresh_token") != account_.value("refresh_token")) {
        account_["refresh_token"] = renewed.value("refresh_token");
        emit authenticated(account_);
    }
}
void CalendarClient::fail(const QString &s, bool reconnect)
{
    cancel();
    if (reconnect)
    {
        access_.clear();
        expires_ = 0;
    }
    emit failed(s, reconnect);
}
void CalendarClient::authorize(const QJsonObject &config, bool write, bool gmail)
{
    startAuthorization(config, write, gmail, false, false);
}
void CalendarClient::authorizeAccount(const QJsonObject &config, bool drive)
{
    startAuthorization(config, false, false, true, drive || driveEnabled());
}
void CalendarClient::retryAccount()
{
    // A Google error page may never redirect to us. Only restart while
    // waiting for that redirect, never during a token exchange or refresh.
    if (!waitingForAccount())
        return;
    // startAuthorization clears pending_ and creates a fresh listener, state
    // and PKCE verifier. Retain only the original request's settings.
    const auto request = pending_;
    authorizeAccount(request, request.value("appData").toBool());
}
void CalendarClient::driveAccess(const std::function<void(const QString &)> &done)
{
    if (!driveEnabled() || !account_["identity"].toBool()) {
        fail("Connect cloud storage first.");
        return;
    }
    withToken([this, done] { done(access_); });
}
void CalendarClient::startAuthorization(const QJsonObject &config, bool write, bool gmail, bool identity, bool drive)
{
    cancel();
    if (config.isEmpty() || !server_.listen(QHostAddress::LocalHost, 0))
    {
        fail("Could not start Google sign-in. Check this build’s Google configuration and browser access.");
        return;
    }
    pending_ = {{"client_id", config["client_id"]}, {"client_secret", config["client_secret"]}};
    if (identity) {
        pending_["identity"] = true;
        pending_["appData"] = drive;
        // Every official Drive login uses the same key service, including on
        // developer machines. Never forward a local desktop secret to it.
        if (drive && config.value("client_id").toString() == superdayClient)
            pending_.remove("client_secret");
    }
    // Preserve the user's existing grants on reconnect. Never infer mail consent
    // from Calendar access or from an unexpected extra scope in a token reply.
    write |= canCreate();
    gmail |= canSend();
    pending_["calendarWrite"] = write;
    pending_["gmailSend"] = gmail;
    verifier_ = randomString();
    state_ = randomString();
    if (verifier_.isEmpty() || state_.isEmpty())
    {
        fail("Could not secure Google sign-in.");
        return;
    }
    redirect_ = QString("http://127.0.0.1:%1/").arg(server_.serverPort());
    const auto challenge = QCryptographicHash::hash(verifier_.toLatin1(), QCryptographicHash::Sha256)
                               .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    QString scopes = "openid email";
    if (identity) {
        if (drive)
            scopes += " " + driveScope + " " + scope;
    } else {
        scopes += " " + (write ? writeScope : scope) + (gmail ? " " + sendScope : QString());
    }
    const bool reconnectAccount = connected();
    auto query = form({{"client_id", config["client_id"].toString()},
                       {"redirect_uri", redirect_},
                       {"response_type", "code"},
                       {"scope", scopes},
                       {"state", state_},
                       {"code_challenge", QString::fromLatin1(challenge)},
                       {"code_challenge_method", "S256"},
                       {"access_type", "offline"},
                       {"prompt", reconnectAccount ? "consent" : "select_account consent"}});
    if (reconnectAccount)
        query += "&" + form({{"login_hint", subject()}});
    timeout_.start(300000);
    emit browserRequested(QUrl::fromEncoded("https://accounts.google.com/o/oauth2/v2/auth?" + query));
}
void CalendarClient::callback()
{
    while (auto *s = server_.nextPendingConnection())
    {
        const int serial = serial_;
        s->setReadBufferSize(16384);
        QTimer::singleShot(10000, s, &QTcpSocket::abort);
        connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
        auto receive = [this, s, serial]
        {
            if (!s->canReadLine())
                return;
            const auto parts = s->readLine().trimmed().split(' ');
            const QUrl url = QUrl::fromEncoded(parts.value(1), QUrl::StrictMode);
            const QUrlQuery q(url);
            bool valid = serial == serial_ && server_.isListening() && url.isRelative() &&
                         url.authority().isEmpty() && parts.value(0) == "GET" && url.path() == "/" &&
                         q.allQueryItemValues("state") == QStringList{state_};
            const auto code = q.queryItemValue("code", QUrl::FullyDecoded);
            const bool approved =
                valid && !code.isEmpty() && !q.hasQueryItem("error") && q.allQueryItemValues("code").size() == 1;
            s->write("HTTP/1.1 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\nCache-Control: "
                     "no-store\r\nConnection: close\r\n\r\n");
            s->write(approved ? "Return to Superday to check your Google connection."
                              : "No authorization received. Return to Superday.");
            s->disconnectFromHost();
            if (!valid)
                return;
            server_.close();
            timeout_.stop();
            if (!approved)
            {
                fail("Google authorization was declined.");
                return;
            }
            emit authorizationReceived();
            exchange(code, [this] { emit authenticated(account_); });
        };
        connect(s, &QTcpSocket::readyRead, this, receive);
        if (s->bytesAvailable())
            receive();
    }
}
void CalendarClient::request(const QUrl &url, const QByteArray &post,
                             const std::function<void(int, const QJsonObject &)> &done,
                             const QString &identityToken, bool json)
{
    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    req.setTransferTimeout(20000);
    if (post.isEmpty() || json)
        req.setRawHeader("Authorization", "Bearer " + (identityToken.isEmpty() ? access_ : identityToken).toUtf8());
    if (!post.isEmpty())
        req.setHeader(QNetworkRequest::ContentTypeHeader, json ? "application/json" : "application/x-www-form-urlencoded");
    auto *reply = post.isEmpty() ? network_->get(req) : network_->post(req, post);
    active_ = reply;
    const int serial = serial_;
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, this,
            [this, serial, reply, done]
            {
                if (serial != serial_)
                    return;
                active_.clear();
                int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                if (http == 201)
                    http = 200;
                if (reply->error() != QNetworkReply::NoError && http == 200)
                    http = 0;
                const auto data = reply->isOpen() ? reply->readAll() : QByteArray();
                const auto doc = QJsonDocument::fromJson(data);
                if (http == 200 && !doc.isObject() && reply->url().path() != "/revoke")
                    http = 0;
                done(http, doc.object());
            });
}
void CalendarClient::exchange(const QString &code, const std::function<void()> &done)
{
    const bool login = !code.isEmpty();
    auto config = login ? pending_ : account_;
    QList<QPair<QString, QString>> fields{{"client_id", config["client_id"].toString()}};
    if (!config["client_secret"].toString().isEmpty())
        fields.append({"client_secret", config["client_secret"].toString()});
    if (login)
        fields.append({{"grant_type", "authorization_code"},
                       {"code", code},
                       {"code_verifier", verifier_},
                       {"redirect_uri", redirect_}});
    else
        fields.append(
            {{"grant_type", "refresh_token"}, {"refresh_token", account_.value("refresh_token").toString()}});
    // Only the official desktop client without a local developer credential
    // uses the fixed Superday exchange. Never forward a custom client or secret.
    const bool hosted = config["client_id"].toString() == superdayClient
                        && config["client_secret"].toString().isEmpty();
    const bool accountLogin = hosted && login && config.value("identity").toBool() && config.value("appData").toBool();
    const QUrl endpoint(accountLogin ? "https://superday-login-539452296319.us-central1.run.app/account-token"
                        : hosted ? "https://superday-login-539452296319.us-central1.run.app/token"
                               : "https://oauth2.googleapis.com/token");
    request(endpoint, form(fields),
            [this, login, accountLogin, config, done](int http, const QJsonObject &result) mutable
            {
                verifier_.clear();
                state_.clear();
                pending_ = {};
                if (http != 200 || result["access_token"].toString().isEmpty())
                {
                    if (result["error"] == "drive_required") {
                        fail("Sign in again and allow Superday to save its own files in Google Drive.");
                        return;
                    }
                    if (result["error"] == "invalid_client" ||
                        result["error_description"].toString().contains("client_secret", Qt::CaseInsensitive)) {
                        fail("Google rejected Superday’s desktop credentials. The app distributor needs to update the Google client configuration.", true);
                        return;
                    }
                    const bool invalid = result["error"] == "invalid_grant";
                    fail(invalid ? "Google authorization expired or was revoked. Reconnect your Google account."
                                 : "Could not reach Google or verify the desktop client. Retry the connection.",
                         invalid);
                    return;
                }
                const auto scopes = result["scope"].toString().split(' ', Qt::SkipEmptyParts);
                if (config["appData"].toBool() && (login || !scopes.isEmpty()) && !scopes.contains(driveScope)) {
                    fail("Cloud storage permission was not granted. Your workspace is unchanged.", !login);
                    return;
                }
                const bool calendarGranted = scopes.contains(scope) || scopes.contains(writeScope);
                // Calendar is optional. Partial consent still gives the user
                // their workspace. A refresh may omit unchanged scopes.
                if (config["identity"].toBool() && (login || !scopes.isEmpty()))
                    config["calendarRead"] = calendarGranted;
                if (!config["identity"].toBool() && (login || !scopes.isEmpty()) && !calendarGranted)
                {
                    fail("Calendar permission was not granted.", !login || !connected());
                    return;
                }
                if (login && config["gmailSend"].toBool() &&
                    (!scopes.contains(sendScope) || result["refresh_token"].toString().isEmpty()))
                {
                    fail("Gmail sending was not authorized. Your previous Google connection is unchanged.");
                    return;
                }
                if (!scopes.isEmpty() && !scopes.contains(sendScope))
                    config.remove("gmailSend");
                if (login && config["calendarWrite"].toBool() &&
                    (!scopes.contains(writeScope) || result["refresh_token"].toString().isEmpty()))
                {
                    fail("Event creation was not authorized for offline use. Your previous connection is unchanged.");
                    return;
                }
                if (!scopes.isEmpty() && !scopes.contains(writeScope))
                    config.remove("calendarWrite");
                const auto access = result["access_token"].toString();
                QString syncSubject;
                if (accountLogin) {
                    const auto key = result.value("sync_key").toString();
                    syncSubject = result.value("sync_subject").toString();
                    static const QRegularExpression validKey(QStringLiteral("^[0-9a-f]{64}\\z"));
                    if (syncSubject.isEmpty() || !validKey.match(key).hasMatch()) {
                        fail("Could not verify your workspace key. Sign in again.");
                        return;
                    }
                    config["syncKey"] = key;
                }
                if (access.contains('\r') || access.contains('\n') ||
                    result["token_type"].toString().compare("Bearer", Qt::CaseInsensitive))
                {
                    fail("Google returned an invalid authorization response.");
                    return;
                }
                if (!result["refresh_token"].toString().isEmpty())
                    config["refresh_token"] = result["refresh_token"];
                if (config["refresh_token"].toString().isEmpty())
                {
                    fail("Offline access was unavailable. Reconnect your Google account.", true);
                    return;
                }
                // Keep the new bearer private to the identity check until the subject matches.
                const auto expires = QDateTime::currentSecsSinceEpoch() + result["expires_in"].toInt() - 60;
                request(
                    QUrl("https://openidconnect.googleapis.com/v1/userinfo"), {},
                    [this, login, config, access, expires, done, syncSubject](int http, const QJsonObject &user) mutable
                    {
                        const auto sub = user["sub"].toString(), email = user["email"].toString();
                        if (http != 200 || sub.isEmpty() || !user["email_verified"].toBool() || email.isEmpty() ||
                            (!subject().isEmpty() && subject() != sub) || (!syncSubject.isEmpty() && syncSubject != sub))
                        {
                            access_.clear();
                            expires_ = 0;
                            fail(http == 200 && !subject().isEmpty() && !sub.isEmpty() && subject() != sub
                                     ? "Select the same Google account to reconnect. For another address, sign out first."
                                     : "Google could not verify your identity. Check sign-in and retry.",
                                 http == 401);
                            return;
                        }
                        config["sub"] = sub;
                        config["email"] = email;
                        access_ = access;
                        expires_ = expires;
                        const bool update = config != account_;
                        account_ = config;
                        if (!login && update)
                            emit authenticated(account_);
                        done();
                    },
                    access);
            });
}
void CalendarClient::withToken(const std::function<void()> &done)
{
    if (!connected())
    {
        fail("Connect a Google account first.", true);
        return;
    }
    if (access_.isEmpty() || expires_ <= QDateTime::currentSecsSinceEpoch())
        exchange({}, done);
    else
        done();
}
void CalendarClient::sendMail(const QVariantMap &review)
{
    const auto message = ThankYou::message(review);
    const auto owner = review["account"].toString(), sender = review["from"].toString();
    if (!canSend() || subject() != owner || email() != sender || message.isEmpty())
    {
        fail("Review the message and connect the correct Gmail account.");
        return;
    }
    cancel();
    withToken([this, message, owner, sender] {
        if (!canSend() || subject() != owner || email() != sender)
        {
            fail("The sender or Gmail permission changed. Review your message again.");
            return;
        }
        // Unlike a calendar insert, a messages.send POST has no safe automatic retry.
        request(QUrl("https://gmail.googleapis.com/gmail/v1/users/me/messages/send?fields=id"),
                QJsonDocument(message).toJson(QJsonDocument::Compact),
                [this](int code, const QJsonObject &data) {
                    const QString id = data["id"].toString();
                    if (code == 200 && !id.isEmpty())
                        emit mailResult(id, false, {});
                    else if (code == 400 || code == 401 || code == 403 || code == 429)
                    {
                        if (code == 401)
                            access_.clear();
                        emit mailResult({}, false, code == 403 ? "Google refused the send. Check Gmail API access and permissions."
                            : code == 401 ? "Gmail authorization expired. Reconnect Google."
                            : code == 429 ? "Gmail rate limit reached. Review again later."
                                          : "Gmail rejected the message. Check the address and subject.");
                    }
                    else
                        emit mailResult({}, true, "No send confirmation. Check Gmail Sent before trying again.");
                }, {}, true);
    });
}
void CalendarClient::createEvent(const QVariantMap &draft)
{
    cancel();
    static const QRegularExpression validId("^[0-9a-f]{32}$");
    const auto id = draft["id"].toString(), title = draft["title"].toString().simplified();
    const auto start = draft["start"].toLongLong(), end = draft["end"].toLongLong();
    if (!canCreate() || draft["subject"] != subject() || !validId.match(id).hasMatch() ||
        title.isEmpty() || title.size() > 260 || start <= 0 || end <= start || end - start > 86400)
    {
        fail("Check the event and authorize creation with the connected account.");
        return;
    }
    auto time = [](qint64 seconds) {
        return QJsonObject{{"dateTime", QDateTime::fromSecsSinceEpoch(seconds, QTimeZone::UTC).toString(Qt::ISODate)}};
    };
    // Build a strict allowlist. Never serialize a meeting, its notes or its attendees.
    QJsonObject body{{"id", id}, {"summary", title}, {"start", time(start)}, {"end", time(end)},
                     {"visibility", "private"}};
    if (draft["reminder"].toBool())
    {
        body["transparency"] = "transparent";
        body["reminders"] = QJsonObject{{"useDefault", false},
            {"overrides", QJsonArray{QJsonObject{{"method", "popup"}, {"minutes", 0}}}}};
    }
    withToken([this, body, draft, id, title, start, end] {
        if (!canCreate() || draft["subject"] != subject())
        {
            fail("Allow event creation with this Google account first.");
            return;
        }
        auto verify = [this, id, title, start, end](int code, const QJsonObject &data) {
            const auto e = event(data, email());
            if (code != 200 || e["id"] != id || e["cancelled"].toBool() || e["title"] != title ||
                e["start"] != start || e["end"] != end || !e["series"].toString().isEmpty())
            {
                fail(code == 401 || code == 403 ? "Check Google Calendar permissions and reconnect."
                                                : "Could not confirm creation. Check Google before retrying.",
                     code == 401);
                return;
            }
            emit created(e);
        };
        const auto fields = "?" + form({{"fields", dates + ",summary"}});
        request(QUrl::fromEncoded(eventsUrl.toUtf8() + fields), QJsonDocument(body).toJson(QJsonDocument::Compact),
                [this, fields, id, verify](int code, const QJsonObject &data) {
                    // A prior POST may have reached Google even if the response was lost.
                    if (code == 409)
                        request(QUrl::fromEncoded(eventsUrl.toUtf8() + "/" + id.toLatin1() + fields), {}, verify);
                    else
                        verify(code, data);
                }, {}, true);
    });
}
void CalendarClient::list()
{
    cancel();
    from_ = QDateTime::currentDateTimeUtc().addDays(-7);
    until_ = from_.addDays(37);
    withToken([this] { listPage({}); });
}
void CalendarClient::listPage(const QString &page)
{
    if (pages_.contains(page))
    {
        fail("Google repeated a page. Retry loading your events.");
        return;
    }
    pages_.insert(page);
    QList<QPair<QString, QString>> args{{"singleEvents", "true"},
                                        {"orderBy", "startTime"},
                                        {"maxResults", "250"},
                                        {"timeMin", from_.toString(Qt::ISODate)},
                                        {"timeMax", until_.toString(Qt::ISODate)},
                                        {"fields", "nextPageToken,items(summary,htmlLink," + dates + ")"}};
    if (!page.isEmpty())
        args.append({"pageToken", page});
    request(QUrl::fromEncoded(eventsUrl.toUtf8() + "?" + form(args)), {},
            [this](int code, const QJsonObject &data)
            {
                if (code != 200 || (data.contains("items") && !data["items"].isArray()))
                {
                    fail(code == 401 ? "Calendar access expired. Reconnect Google."
                                     : "Calendar unavailable. Check your connection, API settings and permissions.",
                         code == 401);
                    return;
                }
                for (const auto &v : data["items"].toArray())
                {
                    auto e = event(v.toObject(), email());
                    if (e.isEmpty() || e["cancelled"].toBool() || eventIds_.contains(e["id"].toString()))
                        continue;
                    eventIds_.insert(e["id"].toString());
                    e.remove("people");
                    e["calendar"] = EventLinks::calendar(v.toObject()["htmlLink"].toString());
                    entries_.append(e);
                }
                const auto next = data["nextPageToken"].toString();
                if (!next.isEmpty())
                {
                    listPage(next);
                    return;
                }
                auto events = std::move(entries_);
                emit listed(events);
            });
}
void CalendarClient::select(const QVariantMap &entry)
{
    cancel();
    withToken(
        [this, entry]
        {
            request(detail(entry, ",summary,htmlLink,source(url),eventType,organizer(displayName,email,self),"
                                  "attendees(displayName,email,self,resource,responseStatus)"), {},
                    [this, entry](int code, const QJsonObject &data)
                    {
                        auto e = event(data, email());
                        if (code != 200 || !sameOccurrence(entry, e) || e["cancelled"].toBool())
                        {
                            fail("Could not confirm that event. Refresh Calendar and select it again.",
                                 code == 401);
                            return;
                        }
                        e["web"] = EventLinks::describe(data, email());
                        emit selected(e);
                    });
        });
}
void CalendarClient::loadSource(const QVariantMap &link)
{
    cancel();
    if (!connected() || link["subject"] != subject() || !safeId(link["id"].toString()))
    {
        fail("In Settings → Account, select the Calendar account used to link this event.");
        return;
    }
    withToken([this, link] {
        request(detail(link, sourceFields), {}, [this, link](int code, const QJsonObject &data) {
            const auto e = event(data, email());
            if (code != 200 || !sameOccurrence(link, e) || e["cancelled"].toBool())
            {
                fail(code == 401 ? "Reconnect Google Calendar to open this event."
                                 : "Could not verify this event on Google Calendar.", code == 401);
                return;
            }
            emit sourceReady(EventLinks::describe(data, email()));
        });
    });
}
void CalendarClient::refresh(const QVariantList &links)
{
    cancel();
    verified_ = unavailable_ = 0;
    for (const auto &v : links)
        if (v.toMap()["subject"] == subject())
            entries_.append(v);
    if (entries_.isEmpty())
    {
        emit refreshed(0, 0);
        return;
    }
    withToken([this] { checkNext(); });
}
void CalendarClient::checkNext()
{
    if (entries_.isEmpty())
    {
        emit refreshed(verified_, unavailable_);
        return;
    }
    const auto link = entries_.takeFirst().toMap();
    request(detail(link), {},
            [this, link](int code, const QJsonObject &data)
            {
                if (code == 401)
                {
                    fail("Google access expired. Reconnect Calendar.", true);
                    return;
                }
                auto e = event(data, email());
                if (code == 200 && sameOccurrence(link, e))
                {
                    ++verified_;
                    emit checked(link, e);
                }
                else
                    ++unavailable_;
                if (!code || code == 429 || code >= 500)
                {
                    unavailable_ += entries_.size();
                    entries_.clear();
                }
                checkNext();
            });
}
void CalendarClient::revoke()
{
    cancel();
    if (!connected())
    {
        fail("No connected account.");
        return;
    }
    request(QUrl("https://oauth2.googleapis.com/revoke"),
            form({{"token", account_.value("refresh_token").toString()}}),
            [this](int http, const QJsonObject &)
            {
                if (http == 200)
                    emit revoked();
                else
                    fail("Could not verify revocation. Retry or disconnect locally and review your Google account "
                         "permissions.");
            });
}
} // namespace ic
