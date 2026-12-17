#pragma once

#include <QByteArray>
#include <QObject>
#include <QStringList>
#include <chrono>

namespace ic {

class AudioCaptureService : public QObject {
    Q_OBJECT
public:
    explicit AudioCaptureService(QObject *parent = nullptr) : QObject(parent) {}
    virtual AudioCaptureService *createMicrophone(QObject *) { return nullptr; }
    static qint64 clockMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    qint64 packetTime() const { return packetTime_ ? packetTime_ : clockMs(); }
    virtual void refreshDevices() = 0;
    virtual QStringList devices() const = 0;
    virtual void start(const QString &source) = 0;
    virtual void stop() = 0;
    virtual bool startPlayback(const QByteArray &pcm16, int sampleRate, int channels) { Q_UNUSED(pcm16); Q_UNUSED(sampleRate); Q_UNUSED(channels); return false; }
    virtual void writePlayback(const QByteArray &pcm16) { Q_UNUSED(pcm16); }
    virtual void stopPlayback() {}
    virtual void setPlaybackPaused(bool paused) { Q_UNUSED(paused); }
    virtual QString backendName() const = 0;

protected:
    qint64 packetTime_ = 0;

signals:
    void pcmReady(const QByteArray &pcm24kMono);
    void levelChanged(float level);
    void devicesChanged();
    void captureOverrun();
    void captureError(const QString &message);
    void captureState(const QString &state);
};

AudioCaptureService *createAudioCapture(QObject *parent);

}  // namespace ic
