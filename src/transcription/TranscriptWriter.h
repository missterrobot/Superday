#pragma once

#include <QThread>
#include <QMutex>
#include <atomic>
#include <memory>
#include <deque>

namespace ic
{
class InterviewVault;
struct CaptureQueue;

// All producers run on the Qt owner thread. The archival thread never calls the live decoder.
class TranscriptWriter final : public QThread
{
    Q_OBJECT
  public:
    explicit TranscriptWriter(const QString &databasePath, const InterviewVault &key, QObject *parent = nullptr,
                              qint64 budgetBytes = 224LL * 1024 * 1024);
    ~TranscriptWriter() override;
    void live(bool active);
    void begin(qint64 id, bool both, const QString &model, bool computerOutput = false);
    bool audio(int source, const QByteArray &pcm, qint64 endSample, qint64 ms);
    bool finalText(qint64 startSample, qint64 endSample, const QString &text, bool endpoint);
    bool gap(int source, qint64 from, qint64 to, const QString &reason);
    void end(qint64 ms);
    void shutdown();
  signals:
    void warning(qint64 session, const QString &message);
    void completed(qint64 session, bool success);

  protected:
    void run() override;

  private:
    const QString path_;
    const qint64 budget_;
    const InterviewVault &key_;
    std::atomic_bool interrupt_{false}, closing_{false};
    std::shared_ptr<CaptureQueue> current_;
    QMutex mutex_;
    std::deque<std::shared_ptr<CaptureQueue>> incoming_;
};
} // namespace ic
