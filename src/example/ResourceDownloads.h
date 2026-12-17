#pragma once

#include <QCryptographicHash>
#include <QDateTime>
#include <QNetworkAccessManager>
#include <QSaveFile>
#include <memory>

namespace ic {

struct Resource {
    QString file;
    QString title;
    int questions; // Zero denotes the example WAV.
    qint64 bytes;
    QByteArray sha256;

    bool matches(const QString &path) const;
};

class ResourceDownloads final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString active READ active NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY changed)
public:
    ResourceDownloads(QNetworkAccessManager &network, const QString &directory);
    static const QList<Resource> &catalog();
    static const Resource *find(const QString &file);
    QString path(const Resource &resource) const;
    bool cached(const Resource &resource) const;
    QString active() const { return reply_ ? current_.file : QString(); }
    double progress() const { return reply_ ? double(bytes_) / current_.bytes : 0; }
    void fetch(const Resource &resource);
    Q_INVOKABLE void cancel();

signals:
    void changed();
    void finished(const QString &file, const QString &error);

private:
    void readData();
    void finish(const QString &error);

    QNetworkAccessManager &network_;
    const QString directory_;
    mutable QHash<QByteArray, QDateTime> verified_;
    Resource current_{};
    QNetworkReply *reply_ = nullptr;
    std::unique_ptr<QSaveFile> output_;
    QCryptographicHash hash_{QCryptographicHash::Sha256};
    qint64 bytes_ = 0;
};

} // namespace ic
