#pragma once
#include "CalendarFixture.h"
#include <QJsonArray>
#include <QUrlQuery>
#include <QDateTime>

namespace fixture {
class Drive final : public QNetworkAccessManager {
public:
    QMap<QString, QByteArray> files;
    QMap<QString, int> versions;
    int transfers = 0, uploads = 0, nextId = 0, lists = 0;
    bool offline = false, failWrite = false;
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &req, QIODevice *data) override
    {
        auto reply = [&](QJsonObject obj, int status = 200) {
            return new Reply(req, status, QJsonDocument(obj).toJson(), this);
        };
        const auto uri = req.url();
        if (offline || uri.host() != "www.googleapis.com" || req.rawHeader("Authorization") != "Bearer fake")
            return reply({}, 503);
        const auto path = uri.path();
        auto id = path.section('/', -1);
        if (op == GetOperation && path == "/drive/v3/files") {
            ++lists;
            if (QUrlQuery(uri).queryItemValue("spaces") != "appDataFolder" ||
                !QUrlQuery(uri).queryItemValue("q").contains("superday-v1.sync"))
                return reply({}, 400);
            QJsonArray list;
            for (auto i = files.constBegin(); i != files.constEnd(); ++i)
                list.append(QJsonObject{{"id",i.key()}, {"version",QString::number(versions[i.key()])},
                    {"size",QString::number(i.value().size())},{"modifiedTime","2026-12-17T03:30:00Z"}});
            return reply({{"files",list}});
        }
        if (op == GetOperation && files.contains(id)) {
            ++transfers;
            return new Reply(req, 200, files[id], this);
        }
        if (op == PostOperation || op == CustomOperation) {
            if (op == PostOperation && (!data || !data->readAll().contains("superday-v1.sync")))
                return reply({},400);
            if (op == CustomOperation && (!files.contains(id) ||
                req.attribute(QNetworkRequest::CustomVerbAttribute).toByteArray() != "PATCH"))
                return reply({},400);
            auto *r = reply({});
            r->setLocation(("https://www.googleapis.com" + path + "?upload_id=example").toUtf8());
            return r;
        }
        if (op == PutOperation && data && !failWrite) {
            ++uploads;
            const auto bytes = data->readAll();
            if (id == "files")
                id = QString::number(++nextId);
            files[id] = bytes;
            ++versions[id];
            return reply({{"id",id},{"size",QString::number(bytes.size())},{"version",QString::number(versions[id])}});
        }
        return reply({}, 503);
    }
};
} // namespace fixture
