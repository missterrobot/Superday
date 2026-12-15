#pragma once

#include <QObject>
#include <atomic>
#include <QMutex>
#include <QString>
#include <QVector>
#include <functional>

struct whisper_context;

namespace ic {

class WhisperEngine : public QObject {
    Q_OBJECT
public:
    explicit WhisperEngine(QObject *parent = nullptr);
    ~WhisperEngine() override;

    static QStringList catalog();
    static QString modelDirectory();
    static qint64 knownBaseEnglishBytes();
    static bool cudaBuilt();

    bool load(const QString &modelPath, QString *error, bool preferCuda = true);
    bool loaded() const;
    QString loadedPath() const { return path_; }
    QString computeDescription() const { return computeDescription_; }
    QString transcribe(const QVector<float> &samples16k, const QString &prompt, QString *error,
                       QStringList *decodedSegments = nullptr, const std::atomic_bool *interrupt = nullptr);
    void unload();

private:
    QMutex mutex_;
    QString path_;
    QString computeDescription_;
    bool preferCuda_ = true;
    ::whisper_context *context_ = nullptr;
};

}  // namespace ic
