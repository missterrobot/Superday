#include "account/DriveBackup.h"
#include "account/WorkspaceBackup.h"
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QDateTime>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QUrlQuery>

namespace ic {
namespace {
const QString filename = QStringLiteral("superday-v1.backup");
const QString syncName = QStringLiteral("superday-v1.sync");
bool validId(const QString &id)
{
    static const QRegularExpression format("^[a-zA-Z0-9_-]{1,256}$");
    return format.match(id).hasMatch();
}
QNetworkRequest request(const QUrl &url, const QString &token)
{
    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    req.setTransferTimeout(60000);
    req.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    return req;
}
}
DriveBackup::DriveBackup(QNetworkAccessManager *network)
    : network_(network ? network : new QNetworkAccessManager(this)) {}
DriveBackup::~DriveBackup() { cancel(); }
void DriveBackup::cancel()
{
    auto old = active_;
    active_.clear();
    if (old)
        old->abort();
}
void DriveBackup::run(QNetworkReply *reply, int limit, Result done)
{
    cancel();
    active_ = reply;
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::readyRead, this, [reply, limit] {
        if (reply->bytesAvailable() > limit)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, limit, done] {
        if (active_ != reply)
            return;
        active_.clear();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if ((code != 200 && code != 201) || reply->error() != QNetworkReply::NoError || reply->bytesAvailable() > limit) {
            emit failed(code == 401 || code == 403 ? "Google Drive denied access. Reconnect cloud storage."
                                                   : "Google Drive could not complete the request. Refresh before retrying.");
            return;
        }
        done(reply->readAll(), QUrl::fromEncoded(reply->rawHeader("Location"), QUrl::StrictMode));
    });
}
void DriveBackup::list(const QString &token)
{
    QUrl url("https://www.googleapis.com/drive/v3/files");
    QUrlQuery q;
    q.addQueryItem("spaces", "appDataFolder");
    q.addQueryItem("q", "trashed = false and name = '" + filename + "'");
    q.addQueryItem("fields", "files(id,createdTime,size)");
    q.addQueryItem("pageSize", "30");
    q.addQueryItem("orderBy", "createdTime desc");
    url.setQuery(q);
    run(network_->get(request(url, token)), 128 * 1024, [this](const QByteArray &data, const QUrl &) {
        const QJsonValue files = QJsonDocument::fromJson(data).object()["files"];
        if (!files.isArray()) {
            emit failed("Google Drive returned an invalid backup list.");
            return;
        }
        QVariantList rows;
        for (auto item : files.toArray()) {
            auto object = item.toObject();
            auto id = object["id"].toString();
            const auto bytes = object["size"].toString().toLongLong();
            const auto date = QDateTime::fromString(object["createdTime"].toString(), Qt::ISODate);
            if (validId(id) && bytes > 0 && bytes <= WorkspaceBackup::maxBytes && date.isValid())
                rows << QVariantMap{{"id", id}, {"label", date.toLocalTime().toString("MMM d, yyyy  h:mm:ss AP")
                                   + "  ·  " + QString::number((bytes + 1023) / 1024) + " KB"}};
        }
        emit listed(rows);
    });
}
void DriveBackup::listSync(const QString &token)
{
    syncPage(token, {}, {}, 0);
}
void DriveBackup::syncPage(const QString &token, const QString &page, QVariantList files, int depth)
{
    QUrl url("https://www.googleapis.com/drive/v3/files");
    QUrlQuery q;
    q.addQueryItem("spaces", "appDataFolder");
    q.addQueryItem("q", "trashed = false and name = '" + syncName + "'");
    q.addQueryItem("fields", "nextPageToken,incompleteSearch,files(id,version,modifiedTime,size)");
    q.addQueryItem("pageSize", "100");
    if (!page.isEmpty())
        q.addQueryItem("pageToken", page);
    url.setQuery(q);
    run(network_->get(request(url, token)), 256 * 1024,
        [this, token, depth, files](const QByteArray &data, const QUrl &) mutable {
        const auto obj = QJsonDocument::fromJson(data).object();
        if (!obj["files"].isArray() || obj["incompleteSearch"].toBool() || depth > 10) {
            emit failed("Drive could not list all synced devices. Will retry.");
            return;
        }
        for (const auto item : obj["files"].toArray()) {
            const auto f = item.toObject();
            const auto size = f["size"].toString().toLongLong();
            if (!validId(f["id"].toString()) || f["version"].toString().isEmpty()
                || size <= 0 || size > WorkspaceBackup::maxBytes || files.size() >= 100) {
                emit failed("Drive returned an incomplete or oversized sync file.");
                return;
            }
            files.append(f.toVariantMap());
        }
        const auto next = obj["nextPageToken"].toString();
        if (!next.isEmpty())
            syncPage(token, next, files, depth + 1);
        else
            emit syncListed(files);
    });
}
void DriveBackup::download(const QString &token, const QString &id, int maximum)
{
    if (!validId(id)) {
        emit failed("Select a valid backup.");
        return;
    }
    QUrl url("https://www.googleapis.com/drive/v3/files/" + id + "?alt=media");
    run(network_->get(request(url, token)), qMin(maximum, WorkspaceBackup::maxBytes),
        [this](const QByteArray &bytes, const QUrl &) { emit downloaded(bytes); });
}
void DriveBackup::upload(const QString &token, const QByteArray &encrypted)
{
    uploadFile(token, encrypted, filename, {});
}
void DriveBackup::uploadSync(const QString &token, const QByteArray &encrypted, const QString &fileId)
{
    uploadFile(token, encrypted, syncName, fileId);
}
void DriveBackup::uploadFile(const QString &token, const QByteArray &encrypted, const QString &name, const QString &fileId)
{
    if ((!encrypted.startsWith("SUPERDAY1") && !encrypted.startsWith("SUPERDAY2")) || encrypted.size() > WorkspaceBackup::maxBytes ||
        (!fileId.isEmpty() && !validId(fileId))) {
        emit failed("Unable to upload this backup.");
        return;
    }
    // Manual backups are immutable. Each device only updates its own sync file.
    const QString path = "/upload/drive/v3/files" + (fileId.isEmpty() ? QString() : "/" + fileId);
    auto req = request(QUrl("https://www.googleapis.com" + path + "?uploadType=resumable&fields=id,size,version"), token);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json; charset=UTF-8");
    req.setRawHeader("X-Upload-Content-Type", "application/octet-stream");
    req.setRawHeader("X-Upload-Content-Length", QByteArray::number(encrypted.size()));
    const QJsonObject meta{{"name", name}, {"parents", QJsonArray{"appDataFolder"}}};
    auto *reply = fileId.isEmpty() ? network_->post(req, QJsonDocument(meta).toJson(QJsonDocument::Compact))
                                   : network_->sendCustomRequest(req, "PATCH", QByteArray("{}"));
    run(reply, 65536, [this, token, encrypted, path, fileId, name](const QByteArray &, const QUrl &location) {
            if (!location.isValid() || location.scheme() != "https" || location.host() != "www.googleapis.com"
                || location.port(443) != 443 || !location.userInfo().isEmpty()
                || location.path() != path || !QUrlQuery(location).hasQueryItem("upload_id")) {
                emit failed("Google Drive returned an invalid upload address.");
                return;
            }
            auto put = request(location, token);
            put.setHeader(QNetworkRequest::ContentTypeHeader, "application/octet-stream");
            run(network_->put(put, encrypted), 65536, [this, fileId, name, size = encrypted.size()](const QByteArray &result, const QUrl &) {
                auto file = QJsonDocument::fromJson(result).object();
                if (!validId(file["id"].toString()) || (!fileId.isEmpty() && file["id"] != fileId)
                    || file["size"].toString().toLongLong() != size)
                    emit failed("Could not confirm the backup. Refresh before retrying.");
                else if (name == syncName)
                    emit syncUploaded(file["id"].toString(), file["version"].toString());
                else
                    emit uploaded();
            });
        });
}
} // namespace ic
