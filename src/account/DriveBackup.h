#pragma once
#include <QNetworkAccessManager>
#include <QPointer>
#include <QVariantList>
#include <functional>

namespace ic {
class DriveBackup final : public QObject {
    Q_OBJECT
public:
    explicit DriveBackup(QNetworkAccessManager *network = nullptr);
    ~DriveBackup() override;
    void list(const QString &token);
    void download(const QString &token, const QString &id, int maximum = 64 * 1024 * 1024);
    void upload(const QString &token, const QByteArray &encrypted);
    void listSync(const QString &token);
    void uploadSync(const QString &token, const QByteArray &encrypted, const QString &fileId);
    void cancel();
signals:
    void listed(const QVariantList &rows);
    void syncListed(const QVariantList &rows);
    void downloaded(const QByteArray &data);
    void uploaded();
    void syncUploaded(const QString &id, const QString &version);
    void failed(const QString &message);
private:
    void uploadFile(const QString &token, const QByteArray &encrypted, const QString &name, const QString &fileId);
    void syncPage(const QString &token, const QString &page, QVariantList files, int depth);
    QNetworkAccessManager *network_;
    QPointer<QNetworkReply> active_;
    using Result = std::function<void(const QByteArray &, const QUrl &)>;
    void run(QNetworkReply *reply, int limit, Result done);
};
}
