#pragma once
#include <QSqlDatabase>
#include <QVariantMap>

namespace ic
{
class InterviewVault;

// One instance per connection. Only the writer calls append or finish.
class TranscriptStore
{
  public:
    // Persisted source IDs also participate in the encrypted record's purpose.
    enum Source { Zoom = 0, Microphone = 1, Computer = 2 };
    TranscriptStore(QSqlDatabase db, const InterviewVault &vault) : db_(db), vault_(vault) {}
    static bool migrate(QSqlDatabase db, QString &error);
    static bool expire(QSqlDatabase db, qint64 now);
    bool begin(qint64 session, bool both, int days, qint64 now);
    bool append(qint64 session, int source, qint64 start, qint64 end, const QString &text, bool gap = false);
    bool finish(qint64 session, bool partial, qint64 duration);
    QVariantMap read(qint64 profile, qint64 session) const;
    bool correct(qint64 profile, qint64 session, qint64 segment, const QString &text, const QString &speaker);
    bool retain(qint64 profile, qint64 session, int days);
    bool remove(qint64 profile, qint64 session);

  private:
    QSqlDatabase db_;
    const InterviewVault &vault_;
};
} // namespace ic
