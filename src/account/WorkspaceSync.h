#pragma once
#include "account/DriveBackup.h"
#include <QCborMap>
#include <QJsonObject>
#include <functional>

namespace ic {
class Database;
class InterviewVault;

// Each installation writes only its own file. A revision includes the last
// counter observed for every device. Incomparable revisions are never applied
// automatically, even when the devices' system clocks disagree.
class WorkspaceSync final : public QObject {
    Q_OBJECT
public:
    explicit WorkspaceSync(QNetworkAccessManager *network = nullptr);
    static constexpr int maxTransfer = 8 * 1024 * 1024;
    void configure(Database &db, InterviewVault &vault, const QString &root, const QString &subject,
                   const QString &guestRoot = {});
    void start(const QString &token, const QString &phrase, const std::function<bool()> &safe,
               const QString &choice = {}, bool accountKey = false);
    bool changedLocally() const;
    void cancel();
    QVariantList conflicts() const { return conflicts_; }
    bool needsLegacyKey() const { return needsLegacyKey_; }
signals:
    void finished(const QString &message, bool problem);
    void applied();
private:
    struct Revision {
        QString device, file, version, label;
        qint64 bytes = 0;
        QJsonObject clock;
        QByteArray hash;
    };
    DriveBackup drive_;
    Database *db_ = nullptr;
    InterviewVault *vault_ = nullptr;
    QString root_, subject_, token_, phrase_, choice_, loadId_;
    QString guestRoot_;
    bool accountKey_ = false, needsLegacyKey_ = false;
    quint64 generation_ = 0;
    QJsonObject state_, pending_;
    QCborMap latestData_;
    QString latestId_;
    QMap<QString, Revision> known_;
    QVariantList queue_, conflicts_;
    QVariantMap downloading_;
    QByteArray previousSet_, conflictSet_, conflictLocal_, pendingHash_;
    qint64 lastChange_ = -1;
    std::function<bool()> safe_;
    void listed(const QVariantList &rows);
    void next();
    void download(const QByteArray &bytes);
    void decoded(const QCborMap &data, qint64 size, bool legacy);
    void apply(const QCborMap &data);
    void decide();
    bool importLocal();
    void complete(const QString &message, bool problem = false);
    void publish(QJsonObject clock, const QByteArray &hash, const QString &device, const QString &file);
    void commit(const QJsonObject &state, const QByteArray &hash);
    bool reserve(qint64 size);
    qint64 changeCount() const;
};
} // namespace ic
