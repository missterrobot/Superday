#pragma once
#include <QByteArray>
#include <QCborMap>
#include <QString>
#include <functional>

namespace ic {
class Database;
class InterviewVault;

namespace WorkspaceBackup {
constexpr int maxBytes = 64 * 1024 * 1024;
QString accountRoot(const QString &base, const QString &subject);
QString current(const QString &root);
// The active directory changes only after every file and database row has been verified.
bool copyLocal(Database &source, const QString &root, QString &error);
QByteArray create(Database &db, const InterviewVault &vault, const QString &subject,
                  const QString &passphrase, QString &error);
bool restore(const QByteArray &backup, const QString &root, const QString &subject,
             const QString &passphrase, QString &error, Database *local = nullptr, bool accountKey = false);
QByteArray fingerprint(Database &db, bool &empty, QString &error);
using EncryptionTask = std::function<QByteArray(QString &)>;
EncryptionTask prepareEncryption(Database &db, const InterviewVault &vault, const QString &subject,
                                 const QString &phrase, const QCborMap &metadata, QString &error, bool accountKey);
QByteArray createSync(Database &db, const InterviewVault &vault, const QString &subject,
                      const QString &phrase, const QCborMap &metadata, QString &error, bool accountKey = false);
QCborMap openSync(const QByteArray &file, const QString &subject, const QString &phrase, QString &error,
                  bool accountKey = false);
bool applySync(const QCborMap &data, Database &local, const QString &root, const QString &phrase,
               const QString &syncState, QString &error);
}
} // namespace ic
