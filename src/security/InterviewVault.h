#pragma once

#include <QString>
#include <functional>

namespace ic
{
class Database;

// Authenticated per-record encryption. Only a wrapped recovery copy can live in SQLite.
class InterviewVault
{
  public:
    explicit InterviewVault(Database &db) : db_(db) {}
    ~InterviewVault();
    bool unlocked() const { return key_.size() == 32; }
    bool initialized() const;
    bool recoverable() const;
    bool open(bool create);
    bool usePassphrase(const QString &passphrase);
    QByteArray seal(const QByteArray &plain, const QByteArray &purpose) const;
    QByteArray read(const QByteArray &sealed, const QByteArray &purpose) const;
    // A self-contained operation for the encryption worker, with no database reference.
    std::function<QByteArray()> backupRecoveryTask(const QString &phrase) const;
    static QByteArray protectBackup(bool encrypt, const QByteArray &data, const QString &phrase, const QString &subject,
                                    bool accountKey = false);

  private:
    Database &db_;
    QByteArray key_;
    bool install(const QByteArray &key, const QByteArray &recovery);
};
} // namespace ic
