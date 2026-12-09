#include "platform/common/AudioCapture.h"

#include "audio/AudioConvert.h"

#include <QTimer>

#if defined(IC_HAVE_PULSE)
#include <pulse/context.h>
#include <pulse/introspect.h>
#include <pulse/stream.h>
#include <pulse/thread-mainloop.h>
#endif

namespace ic {
namespace {

#if defined(IC_HAVE_PULSE)

class PulseAudioCapture final : public AudioCaptureService {
public:
    explicit PulseAudioCapture(QObject *parent = nullptr)
        : AudioCaptureService(parent)
    {
        loop_ = pa_threaded_mainloop_new();
        pa_threaded_mainloop_start(loop_);
    }

    ~PulseAudioCapture() override
    {
        stop();
        if (context_) {
            pa_threaded_mainloop_lock(loop_);
            pa_context_disconnect(context_);
            pa_context_unref(context_);
            context_ = nullptr;
            pa_threaded_mainloop_unlock(loop_);
        }
        if (loop_) {
            pa_threaded_mainloop_stop(loop_);
            pa_threaded_mainloop_free(loop_);
        }
    }

    QString backendName() const override { return QStringLiteral("PipeWire PulseAudio"); }

    void refreshDevices() override
    {
        ensureContext();
    }

    QStringList devices() const override { return devices_; }

    void start(const QString &source) override
    {
        stop();
        ensureContext();
        pa_threaded_mainloop_lock(loop_);
        if (!context_ || pa_context_get_state(context_) != PA_CONTEXT_READY) {
            pa_threaded_mainloop_unlock(loop_);
            emit captureError(QStringLiteral("PulseAudio is not ready."));
            return;
        }
        pa_sample_spec spec{PA_SAMPLE_S16LE, 48000, 1};
        stream_ = pa_stream_new(context_, "Interview Copilot capture", &spec, nullptr);
        pa_stream_set_read_callback(stream_, &PulseAudioCapture::readCallback, this);
        pa_stream_set_state_callback(stream_, &PulseAudioCapture::streamState, this);
        const QByteArray name = source.toUtf8();
        const char *device = name.isEmpty() || name == "default" ? nullptr : name.constData();
        if (pa_stream_connect_record(stream_, device, nullptr, PA_STREAM_ADJUST_LATENCY) < 0) {
            pa_stream_unref(stream_);
            stream_ = nullptr;
            pa_threaded_mainloop_unlock(loop_);
            emit captureError(QStringLiteral("Could not open the selected audio source."));
            return;
        }
        pa_threaded_mainloop_unlock(loop_);
        emit captureState(QStringLiteral("listening"));
    }

    void stop() override
    {
        if (!loop_ || !stream_)
            return;
        pa_threaded_mainloop_lock(loop_);
        pa_stream_disconnect(stream_);
        pa_stream_unref(stream_);
        stream_ = nullptr;
        pa_threaded_mainloop_unlock(loop_);
        emit captureState(QStringLiteral("stopped"));
    }

private:
    void ensureContext()
    {
        if (context_)
            return;
        pa_threaded_mainloop_lock(loop_);
        context_ = pa_context_new(pa_threaded_mainloop_get_api(loop_), "InterviewCopilot");
        pa_context_set_state_callback(context_, &PulseAudioCapture::contextState, this);
        pa_context_connect(context_, nullptr, PA_CONTEXT_NOFLAGS, nullptr);
        pa_threaded_mainloop_unlock(loop_);
    }

    void listSources()
    {
        pa_threaded_mainloop_lock(loop_);
        pa_operation *op = pa_context_get_source_info_list(context_, &PulseAudioCapture::sourceInfo, this);
        if (op)
            pa_operation_unref(op);
        pa_threaded_mainloop_unlock(loop_);
    }

    static void contextState(pa_context *context, void *userdata)
    {
        auto *self = static_cast<PulseAudioCapture *>(userdata);
        const auto state = pa_context_get_state(context);
        if (state == PA_CONTEXT_READY)
            self->listSourcesUnlocked();
        else if (state == PA_CONTEXT_FAILED)
            QMetaObject::invokeMethod(self, [self] {
                emit self->captureError(QStringLiteral("PulseAudio connection failed."));
            }, Qt::QueuedConnection);
    }

    void listSourcesUnlocked()
    {
        devices_.clear();
        devices_.push_back(QStringLiteral("default"));
        pa_operation *op = pa_context_get_source_info_list(context_, &PulseAudioCapture::sourceInfo, this);
        if (op)
            pa_operation_unref(op);
    }

    static void sourceInfo(pa_context *, const pa_source_info *info, int eol, void *userdata)
    {
        auto *self = static_cast<PulseAudioCapture *>(userdata);
        if (eol) {
            QMetaObject::invokeMethod(self, [self] { emit self->devicesChanged(); }, Qt::QueuedConnection);
            return;
        }
        if (info && info->name)
            self->devices_.push_back(QString::fromUtf8(info->name));
    }

    static void streamState(pa_stream *stream, void *userdata)
    {
        auto *self = static_cast<PulseAudioCapture *>(userdata);
        if (pa_stream_get_state(stream) == PA_STREAM_FAILED) {
            QMetaObject::invokeMethod(self, [self] {
                emit self->captureError(QStringLiteral("The audio source disconnected."));
            }, Qt::QueuedConnection);
        }
    }

    static void readCallback(pa_stream *stream, size_t, void *userdata)
    {
        auto *self = static_cast<PulseAudioCapture *>(userdata);
        const void *data = nullptr;
        size_t nbytes = 0;
        if (pa_stream_peek(stream, &data, &nbytes) < 0 || nbytes == 0)
            return;
        QByteArray pcm;
        if (data)
            pcm = QByteArray(static_cast<const char *>(data), int(nbytes));
        pa_stream_drop(stream);
        if (pcm.isEmpty())
            return;
        const pa_sample_spec *spec = pa_stream_get_sample_spec(stream);
        AudioFormat format;
        format.sampleRate = spec ? spec->rate : 48000;
        format.channels = spec ? spec->channels : 1;
        if (spec && spec->format == PA_SAMPLE_FLOAT32LE)
            format.encoding = AudioFormat::Encoding::F32LE;
        else if (spec && spec->format != PA_SAMPLE_S16LE) {
            QMetaObject::invokeMethod(self, [self] {
                emit self->captureError(QStringLiteral("The audio source uses an unsupported sample format."));
            }, Qt::QueuedConnection);
            return;
        }
        const QByteArray converted = AudioConvert::toPcm16Mono(pcm, format, 24000);
        const float level = AudioConvert::rmsLevel(converted);
        QMetaObject::invokeMethod(self, [self, converted, level] {
            emit self->levelChanged(level);
            emit self->pcmReady(converted);
        }, Qt::QueuedConnection);
    }

    pa_threaded_mainloop *loop_ = nullptr;
    pa_context *context_ = nullptr;
    pa_stream *stream_ = nullptr;
    QStringList devices_;
};

#endif

class UnavailableCapture final : public AudioCaptureService {
public:
    using AudioCaptureService::AudioCaptureService;
    void refreshDevices() override { emit captureError(QStringLiteral("No audio backend was compiled.")); }
    QStringList devices() const override { return {}; }
    void start(const QString &) override { emit captureError(QStringLiteral("Audio capture is unavailable.")); }
    void stop() override {}
    QString backendName() const override { return QStringLiteral("unavailable"); }
};

}  // namespace

AudioCaptureService *createAudioCapture(QObject *parent)
{
#if defined(IC_HAVE_PULSE)
    return new PulseAudioCapture(parent);
#else
    return new UnavailableCapture(parent);
#endif
}

}  // namespace ic
