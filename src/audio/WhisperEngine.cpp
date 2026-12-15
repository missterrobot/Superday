#include "audio/WhisperEngine.h"

#include "platform/common/PlatformInfo.h"
#include "transcription/TranscriptReconciler.h"

#include <QDir>
#include <QMutex>
#include <QThread>

#if defined(IC_HAVE_WHISPER)
#include <whisper.h>
#if defined(GGML_USE_CUDA)
#include <ggml-backend.h>
#endif
#endif

namespace ic {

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
    const QString path = appDataDirectory() + QStringLiteral("/whisper");
    QDir().mkpath(path);
    return path;
}

qint64 WhisperEngine::knownBaseEnglishBytes()
{
    return 147964211;
}

bool WhisperEngine::cudaBuilt()
{
#if defined(IC_HAVE_WHISPER) && defined(GGML_USE_CUDA)
    return true;
#else
    return false;
#endif
}

bool WhisperEngine::load(const QString &modelPath, QString *error, bool preferCuda)
{
    if (error)
        error->clear();
#if !defined(IC_HAVE_WHISPER)
    Q_UNUSED(modelPath);
    Q_UNUSED(preferCuda);
    if (error)
        *error = QStringLiteral("whisper.cpp was not linked into this build.");
    return false;
#else
    QMutexLocker lock(&mutex_);
    if (context_ && path_ == modelPath && preferCuda_ == preferCuda)
        return true;
    unload();
    if (modelPath.isEmpty()) {
        if (error)
            *error = QStringLiteral("Choose a Whisper model for local transcription.");
        return false;
    }
    const QByteArray path = modelPath.toUtf8();
    auto params = whisper_context_default_params();
    QString compute = QStringLiteral("CPU");
#if defined(GGML_USE_CUDA)
    if (preferCuda) {
        const auto cuda = ggml_backend_reg_by_name("CUDA");
        compute = QStringLiteral("CPU (CUDA device unavailable)");
        int gpuIndex = 0;
        // Whisper indexes GPU devices in registry order, excluding CPU devices.
        for (size_t i = 0; cuda && i < ggml_backend_dev_count(); ++i) {
            const auto device = ggml_backend_dev_get(i);
            const auto type = ggml_backend_dev_type(device);
            if (type != GGML_BACKEND_DEVICE_TYPE_GPU && type != GGML_BACKEND_DEVICE_TYPE_IGPU)
                continue;
            if (ggml_backend_dev_backend_reg(device) == cuda) {
                params.use_gpu = true;
                params.gpu_device = gpuIndex;
                context_ = whisper_init_from_file_with_params(path.constData(), params);
                compute = context_ ? QStringLiteral("CUDA (%1)").arg(QString::fromUtf8(ggml_backend_dev_description(device)))
                                   : QStringLiteral("CPU (CUDA model initialization failed)");
                break;
            }
            ++gpuIndex;
        }
    }
#endif
    if (!context_) {
        params.use_gpu = false;
        context_ = whisper_init_from_file_with_params(path.constData(), params);
    }
    if (!context_) {
        if (error)
            *error = QStringLiteral("Whisper could not open %1.").arg(modelPath);
        return false;
    }
    path_ = modelPath;
    computeDescription_ = compute;
    preferCuda_ = preferCuda;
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
    computeDescription_.clear();
}

QString WhisperEngine::transcribe(const QVector<float> &samples16k, const QString &prompt, QString *error,
                                  QStringList *decodedSegments, const std::atomic_bool *interrupt)
{
    if (decodedSegments)
        decodedSegments->clear();
#if !defined(IC_HAVE_WHISPER)
    Q_UNUSED(samples16k);
    Q_UNUSED(prompt);
    if (error)
        *error = QStringLiteral("whisper.cpp was not linked into this build.");
    return {};
#else
    QMutexLocker lock(&mutex_);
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
    if (interrupt) {
        params.n_threads = 2;
        params.abort_callback_user_data = const_cast<std::atomic_bool *>(interrupt);
        params.abort_callback = [](void *flag) { return static_cast<std::atomic_bool *>(flag)->load(); };
    }
    if (whisper_full(context_, params, samples16k.constData(), samples16k.size()) != 0) {
        if (error)
            *error = QStringLiteral("Whisper inference failed.");
        return {};
    }
    QString text;
    const int segments = whisper_full_n_segments(context_);
    for (int i = 0; i < segments; ++i) {
        const char *piece = whisper_full_get_segment_text(context_, i);
        if (piece) {
            const auto decoded = QString::fromUtf8(piece);
            text += decoded;
            if (decodedSegments && !decoded.trimmed().isEmpty())
                decodedSegments->append(decoded.trimmed());
        }
    }
    return text.trimmed();
#endif
}

}  // namespace ic
