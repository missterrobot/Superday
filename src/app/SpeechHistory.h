#pragma once
#include "transcription/TranscriptWriter.h"
#include "persistence/TranscriptStore.h"
#include <QQueue>
#include <QSet>
#include <QTimer>

namespace ic
{
class Backend;
class AudioCaptureService;

class SpeechHistory final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList microphones READ microphones NOTIFY devicesChanged)
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(bool requiresConfirmation READ requiresConfirmation CONSTANT)
    Q_PROPERTY(bool both READ both NOTIFY changed)
    Q_PROPERTY(bool muted READ muted NOTIFY changed)
    Q_PROPERTY(bool paused READ paused NOTIFY changed)
    Q_PROPERTY(bool finishing READ finishing NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString warning READ warning NOTIFY changed)
    Q_PROPERTY(QVariantMap lastResult READ lastResult NOTIFY changed)
  public:
    explicit SpeechHistory(Backend *owner, InterviewVault &vault);
    ~SpeechHistory() override;
    bool requiresConfirmation() const;
    bool active() const { return session_ != 0; }
    bool both() const { return active() && both_; }
    bool muted() const { return muted_; }
    bool paused() const { return paused_ || livePaused_; }
    bool finishing() const { return !pending_.isEmpty(); }
    QString status() const;
    QVariantMap lastResult() const;
    void transcriptionFailed();
    QString warning() const { return warning_; }
    QStringList microphones() const;
    Q_INVOKABLE void refreshDevices();
    Q_INVOKABLE void toggleMute();
    Q_INVOKABLE void toggleSaving();
    Q_INVOKABLE QVariantMap read(qint64 session) const;
    Q_INVOKABLE bool correct(qint64 session, qint64 segment, const QString &text, const QString &speaker);
    Q_INVOKABLE bool retain(qint64 session, int days);
    Q_INVOKABLE void exportText(qint64 session);
    Q_INVOKABLE bool remove(qint64 session);
    bool validate(int mode, const QString &mic, bool confirmed);
    void begin(qint64 session, int mode, const QString &mic);
    void livePause(bool value);
    void stop();
    void shutdown();
    void zoomAudio(const QByteArray &mono, qint64 endSample);
    void zoomFinal(qint64 session, qint64 first, qint64 last, const QString &text, bool endpoint);
    void remoteCommit(qint64 sample);
    void remoteId(const QString &item);
    void remoteFinal(const QString &item, const QString &text);
    void sourceState(bool microphone, bool connected);
    void prioritizeLive(bool active);
  signals:
    void devicesChanged();
    void changed();
    void expired();

  private:
    Backend *b;
    TranscriptStore store_;
    TranscriptWriter writer_;
    AudioCaptureService *mic_ = nullptr;
    QTimer cleanup_;
    QSet<qint64> pending_;
    QString warning_, device_;
    qint64 lastSession_ = 0;
    qint64 session_ = 0, origin_ = 0, pausedSince_ = -1, muteSince_ = -1, allowedAfter_ = 0, micAfter_ = 0;
    qint64 disconnected_[2] = {-1, -1};
    bool both_ = false, muted_ = false, paused_ = false, livePaused_ = false;
    qint64 remoteFrom_ = 0, zoomAfter_ = -1, lastMic_ = 0;
    QQueue<QPair<qint64, qint64>> commits_;
    QHash<QString, QPair<qint64, qint64>> items_;
    qint64 elapsed() const;
    void updatePause(bool previous);
    void updateMic();
    void warn(const QString &message);
    bool editable(qint64 session) const;
    bool report(bool success);
};
} // namespace ic
