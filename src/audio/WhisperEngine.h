#pragma once

#include <QObject>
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

    bool load(const QString &modelPath, QString *error);
    bool loaded() const;
    QString loadedPath() const { return path_; }
    QString transcribe(const QVector<float> &samples16k, const QString &prompt, QString *error);
    void unload();

private:
    QString path_;
    ::whisper_context *context_ = nullptr;
};

}  // namespace ic
