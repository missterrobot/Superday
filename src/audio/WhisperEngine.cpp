#include "audio/WhisperEngine.h"

#include "platform/common/PlatformInfo.h"
#include "transcription/TranscriptVocabulary.h"

#include <QDir>
#include <QMutex>
#include <QFileInfo>
#include "acceleration/GpuSession.h"

#if defined(IC_HAVE_WHISPER)
#include "audio/WhisperDecode.h"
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
    return {QStringLiteral("tiny.en"), QStringLiteral("base.en"), QStringLiteral("small.en")};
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

QString WhisperEngine::computeDescription() const
{
    return gpuLost_ ? QStringLiteral("CPU (GPU stopped responding)") : computeDescription_;
}

bool WhisperEngine::accelerationAvailable()
{
#if defined(IC_HAVE_WHISPER) && defined(GGML_USE_CUDA)
    return true;
#elif defined(IC_HAVE_WHISPER)
    return QFileInfo(GpuSession::executable()).isExecutable();
#else
    return false;
#endif
}

bool WhisperEngine::load(const QString &modelPath, QString *error, bool preferGpu)
{
    if (error)
        error->clear();
#if !defined(IC_HAVE_WHISPER)
    Q_UNUSED(modelPath);
    Q_UNUSED(preferGpu);
    if (error)
        *error = QStringLiteral("whisper.cpp was not linked into this build.");
    return false;
#else
    QMutexLocker lock(&mutex_);
    if (loaded() && path_ == modelPath && preferGpu_ == preferGpu)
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
    if (preferGpu) {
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
    accelerated_ = context_ != nullptr;
#else
    if (preferGpu && accelerationAvailable()) {
        auto session = std::make_unique<GpuSession>();
        if (session->start(modelPath, compute)) {
            gpu_ = std::move(session);
            accelerated_ = true;
        }
    }
#endif
    if (!context_ && !gpu_) {
        params.use_gpu = false;
        context_ = whisper_init_from_file_with_params(path.constData(), params);
    }
    if (!context_ && !gpu_) {
        if (error)
            *error = QStringLiteral("Whisper could not open %1.").arg(modelPath);
        return false;
    }
    path_ = modelPath;
    computeDescription_ = compute;
    preferGpu_ = preferGpu;
    return true;
#endif
}

bool WhisperEngine::loaded() const
{
    return !path_.isEmpty();
}

void WhisperEngine::unload()
{
#if defined(IC_HAVE_WHISPER)
    if (context_)
        whisper_free(context_);
#endif
    context_ = nullptr;
    gpu_.reset();
    accelerated_ = false;
    gpuLost_ = false;
    path_.clear();
    computeDescription_.clear();
}

QString WhisperEngine::transcribe(const QVector<float> &samples16k, const QString &prompt, QString *error,
                                  QStringList *decodedSegments, const std::atomic_bool *interrupt, Pass pass)
{
    if (decodedSegments)
        decodedSegments->clear();
#if !defined(IC_HAVE_WHISPER)
    Q_UNUSED(samples16k);
    Q_UNUSED(prompt);
    Q_UNUSED(interrupt);
    Q_UNUSED(pass);
    if (error)
        *error = QStringLiteral("whisper.cpp was not linked into this build.");
    return {};
#else
    QMutexLocker lock(&mutex_);
    if (!loaded()) {
        if (error)
            *error = QStringLiteral("Load a Whisper model before transcribing.");
        return {};
    }
    if (samples16k.size() < WHISPER_SAMPLE_RATE / 2) {
        if (error)
            *error = QStringLiteral("Not enough speech audio yet.");
        return {};
    }
    const QByteArray promptBytes = (prompt.trimmed().isEmpty() ? TranscriptVocabulary().prompt() : prompt).toUtf8();
    QStringList segments;
    if (gpu_ && !gpu_->decode(samples16k, promptBytes, segments)) {
        // Discard partial replies. Re-run this exact window and stay on CPU.
        gpu_.reset();
        gpuLost_ = true;
        segments.clear();
        emit accelerationLost();
    }
    if (!gpu_) {
        if (!context_) {
            auto params = whisper_context_default_params();
            params.use_gpu = false;
            context_ = whisper_init_from_file_with_params(path_.toUtf8().constData(), params);
        }
        const bool quick = pass == Pass::Preview && !accelerated();
        if (!context_ || !decodeSpeech(context_, samples16k, promptBytes, segments, quick,
                                       interrupt, interrupt && pass == Pass::Full, pass == Pass::Pause)) {
            if (error)
                *error = QStringLiteral("Whisper inference failed.");
            return {};
        }
    }
    if (decodedSegments) {
        for (const auto &piece : segments)
            if (!piece.trimmed().isEmpty())
                decodedSegments->append(piece.trimmed());
    }
    return segments.join(QString()).trimmed();
#endif
}

}  // namespace ic
