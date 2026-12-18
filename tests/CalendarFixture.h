#pragma once
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <cstring>

namespace fixture
{
class Reply final : public QNetworkReply
{
    QByteArray buffer_;

  public:
    Reply(const QNetworkRequest &req, int status, QByteArray body, QObject *owner, bool hold = false)
        : QNetworkReply(owner), buffer_(body)
    {
        setRequest(req);
        setUrl(req.url());
        if (status)
            setAttribute(QNetworkRequest::HttpStatusCodeAttribute, status);
        else
            setError(QNetworkReply::HostNotFoundError, "Offline");
        open(QIODevice::ReadOnly);
        if (hold)
            return;
        QTimer::singleShot(0, this,
                           [this]
                           {
                               if (isFinished())
                                   return;
                               setFinished(true);
                               emit readyRead();
                               emit finished();
                           });
    }
    void setLocation(const QByteArray &location) { setRawHeader("Location", location); }
    void abort() override
    {
        if (!isFinished())
        {
            setFinished(true);
            setError(OperationCanceledError, "Canceled");
            emit finished();
        }
    }
    qint64 bytesAvailable() const override { return buffer_.size() + QNetworkReply::bytesAvailable(); }
    qint64 readData(char *dest, qint64 max) override
    {
        if (buffer_.isEmpty())
            return -1;
        const auto n = qMin(max, buffer_.size());
        std::memcpy(dest, buffer_.constData(), n);
        buffer_.remove(0, n);
        return n;
    }
};
class Network final : public QNetworkAccessManager
{
  public:
    struct Call
    {
        Operation method;
        QNetworkRequest request;
        QByteArray body;
    };
    QList<Call> calls;
    bool holdIdentity = false;
    QByteArray nextLocation;
    QList<QPair<int, QByteArray>> responses;
    void queue(QJsonObject data, int status = 200)
    {
        responses.append(qMakePair(status, QJsonDocument(data).toJson(QJsonDocument::Compact)));
    }
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &req, QIODevice *data) override
    {
        calls.append(Call{op, req, data ? data->readAll() : QByteArray()});
        const auto response = responses.isEmpty() ? qMakePair(500, QByteArray()) : responses.takeFirst();
        auto *reply = new Reply(req, response.first, response.second, this,
                                holdIdentity && req.url().path() == "/v1/userinfo");
        if (!nextLocation.isEmpty()) {
            reply->setLocation(nextLocation);
            nextLocation.clear();
        }
        return reply;
    }
};
inline QJsonObject credentials()
{
    return {{"client_id", "sample.apps.googleusercontent.com"},
            {"client_secret", "fixture-only"},
            {"sub", "example-id"},
            {"email", "sample@example.org"},
            {"refresh_token", "fictional-refresh"}};
}
inline QJsonObject token()
{
    return {{"token_type", "Bearer"},
            {"access_token", "fictional-access"},
            {"expires_in", 3600},
            {"refresh_token", "fictional-refresh"},
            {"scope", "openid https://www.googleapis.com/auth/userinfo.email "
                      "https://www.googleapis.com/auth/calendar.events.owned.readonly"}};
}
inline QJsonObject identity()
{
    return {{"sub", "example-id"}, {"email", "sample@example.org"}, {"email_verified", true}};
}
inline QJsonObject event()
{
    return QJsonDocument::fromJson(R"({
        "id":"meeting_20300311T150000Z","summary":"Private event title","status":"confirmed",
        "description":"This must never be saved","recurringEventId":"meeting",
        "originalStartTime":{"dateTime":"2030-03-11T11:00:00-04:00"},
        "start":{"dateTime":"2030-03-11T12:00:00","timeZone":"America/New_York"},
        "end":{"dateTime":"2030-03-11T12:45:00-04:00"},
        "attendees":[{"email":"sample@example.org","self":true},{"email":"room@example.org","resource":true},
          {"email":"alex@example.org","displayName":"Alex Lane"},{"email":"recruiter@example.org","displayName":"Sam Lee"},
          {"email":"declined@example.org","responseStatus":"declined"}],
        "organizer":{"email":"alex@example.org"}
    })")
        .object();
}
} // namespace fixture
