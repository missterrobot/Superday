#pragma once

#include <QObject>
#include <QStringList>

namespace ic {

class AudioCaptureService : public QObject {
    Q_OBJECT
public:
    explicit AudioCaptureService(QObject *parent = nullptr) : QObject(parent) {}
    virtual void refreshDevices() = 0;
    virtual QStringList devices() const = 0;
    virtual void start(const QString &source) = 0;
    virtual void stop() = 0;
    virtual QString backendName() const = 0;

signals:
    void pcmReady(const QByteArray &pcm24kMono);
    void levelChanged(float level);
    void devicesChanged();
    void captureError(const QString &message);
    void captureState(const QString &state);
};

AudioCaptureService *createAudioCapture(QObject *parent);

}  // namespace ic
