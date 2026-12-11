#include "audio/WhisperEngine.h"

#include "transcription/TranscriptReconciler.h"

#include <QDir>
#include <QMutex>
#include <QStandardPaths>
#include <QThread>

#if defined(IC_HAVE_WHISPER)
#include <whisper.h>
#endif

namespace ic {
namespace {
QMutex gWhisperMutex;
}

WhisperEngine::WhisperEngine(QObject *parent)
    : QObject(parent)
{
}

WhisperEngine::~WhisperEngine()
{
    unload();
}

QStringList WhisperEngine::catalog()
{
    return {QStringLiteral("tiny.en"), QStringLiteral("base.en"), QStringLiteral("small.en"),
            QStringLiteral("medium.en"), QStringLiteral("large-v3-turbo")};
}

QString WhisperEngine::modelDirectory()
{
    const QString path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/whisper");
    QDir().mkpath(path);
    return path;
}

qint64 WhisperEngine::knownBaseEnglishBytes()
{
    return 147964211;
}

bool WhisperEngine::load(const QString &modelPath, QString *error)
{
#if !defined(IC_HAVE_WHISPER)
    Q_UNUSED(modelPath);
    if (error)
        *error = QStringLiteral("whisper.cpp was not linked into this build.");
    return false;
#else
    QMutexLocker lock(&gWhisperMutex);
    if (context_ && path_ == modelPath)
        return true;
    unload();
    auto params = whisper_context_default_params();
    params.use_gpu = false;
    context_ = whisper_init_from_file_with_params(modelPath.toUtf8().constData(), params);
    if (!context_) {
        if (error)
            *error = QStringLiteral("Whisper could not open %1.").arg(modelPath);
        return false;
    }
    path_ = modelPath;
    return true;
#endif
}

bool WhisperEngine::loaded() const
{
    return context_ != nullptr;
}

void WhisperEngine::unload()
{
#if defined(IC_HAVE_WHISPER)
    if (context_)
        whisper_free(context_);
#endif
    context_ = nullptr;
    path_.clear();
}

QString WhisperEngine::transcribe(const QVector<float> &samples16k, const QString &prompt, QString *error)
{
#if !defined(IC_HAVE_WHISPER)
    Q_UNUSED(samples16k);
    Q_UNUSED(prompt);
    if (error)
        *error = QStringLiteral("whisper.cpp was not linked into this build.");
    return {};
#else
    QMutexLocker lock(&gWhisperMutex);
    if (!context_) {
        if (error)
            *error = QStringLiteral("Load a Whisper model before transcribing.");
        return {};
    }
    if (samples16k.size() < WHISPER_SAMPLE_RATE / 2) {
        if (error)
            *error = QStringLiteral("Not enough speech audio yet.");
        return {};
    }
    auto params = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
    params.print_progress = false;
    params.print_realtime = false;
    params.print_timestamps = false;
    params.no_context = true;
    params.no_timestamps = false;
    params.single_segment = false;
    params.temperature_inc = 0.0f;
    params.language = "en";
    const QByteArray promptBytes = (prompt.trimmed().isEmpty() ? TranscriptReconciler::promptFromText({}) : prompt).toUtf8();
    params.initial_prompt = promptBytes.constData();
    params.n_threads = qBound(2, QThread::idealThreadCount() / 2, 8);
    if (whisper_full(context_, params, samples16k.constData(), samples16k.size()) != 0) {
        if (error)
            *error = QStringLiteral("Whisper inference failed.");
        return {};
    }
    QString text;
    const int segments = whisper_full_n_segments(context_);
    for (int i = 0; i < segments; ++i) {
        const char *piece = whisper_full_get_segment_text(context_, i);
        if (piece)
            text += QString::fromUtf8(piece);
    }
    return text.trimmed();
#endif
}

}  // namespace ic
