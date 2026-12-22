#pragma once

#include <QObject>
#include <atomic>
#include <QMutex>
#include <QString>
#include <QVector>
#include <memory>

struct whisper_context;

namespace ic {

class GpuSession;

class WhisperEngine : public QObject {
    Q_OBJECT
public:
    explicit WhisperEngine(QObject *parent = nullptr);
    ~WhisperEngine() override;

    static QStringList catalog();
    static QString modelDirectory();
    static qint64 knownBaseEnglishBytes();
    static bool accelerationAvailable();

    bool load(const QString &modelPath, QString *error, bool preferGpu = true);
    bool loaded() const;
    QString loadedPath() const { return path_; }
    QString computeDescription() const;
    bool accelerated() const { return accelerated_ && !gpuLost_; }
    bool prefersGpu() const { return preferGpu_; }
    enum class Pass { Full, Preview, Pause };
    QString transcribe(const QVector<float> &samples16k, const QString &prompt, QString *error,
                       QStringList *decodedSegments = nullptr, const std::atomic_bool *interrupt = nullptr,
                       Pass pass = Pass::Full);
    void unload();

signals:
    void accelerationLost();

private:
    std::unique_ptr<GpuSession> gpu_;
    std::atomic_bool gpuLost_{false};
    bool accelerated_ = false;
    QMutex mutex_;
    QString path_;
    QString computeDescription_;
    bool preferGpu_ = true;
    ::whisper_context *context_ = nullptr;
};

}  // namespace ic
