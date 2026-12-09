#include "platform/common/AudioCapture.h"

#include "audio/AudioConvert.h"

#include <QHash>
#include <QTimer>

#if defined(IC_HAVE_PULSE)
#include <pulse/context.h>
#include <pulse/introspect.h>
#include <pulse/stream.h>
#include <pulse/def.h>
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
        if (!loop_)
            return;
        pa_threaded_mainloop_lock(loop_);
        pendingSource_ = source;
        pendingStart_ = true;
        pa_threaded_mainloop_unlock(loop_);
        ensureContext();
        pa_threaded_mainloop_lock(loop_);
        if (context_ && pa_context_get_state(context_) == PA_CONTEXT_READY)
            openStreamUnlocked();
        else if (context_ && pa_context_get_state(context_) == PA_CONTEXT_FAILED) {
            pendingStart_ = false;
            pa_threaded_mainloop_unlock(loop_);
            emit captureError(QStringLiteral("PulseAudio connection failed."));
            return;
        }
        pa_threaded_mainloop_unlock(loop_);
    }

    void stop() override
    {
        if (!loop_)
            return;
        pa_threaded_mainloop_lock(loop_);
        pendingStart_ = false;
        pendingSource_.clear();
        const bool hadStream = stream_ != nullptr;
        if (stream_) {
            pa_stream_disconnect(stream_);
            pa_stream_unref(stream_);
            stream_ = nullptr;
        }
        pa_threaded_mainloop_unlock(loop_);
        if (hadStream)
            emit captureState(QStringLiteral("stopped"));
    }

    bool startPlayback(const QByteArray &pcm16, int sampleRate, int channels) override
    {
        Q_UNUSED(pcm16);
        if (sampleRate <= 0 || !loop_)
            return false;
        stopPlayback();
        ensureContext();
        pa_threaded_mainloop_lock(loop_);
        playRate_ = sampleRate;
        playChannels_ = qBound(1, channels, 8);
        playPending_ = true;
        if (context_ && pa_context_get_state(context_) == PA_CONTEXT_READY)
            openPlaybackUnlocked();
        const bool accepted = playPending_ || playStream_;
        pa_threaded_mainloop_unlock(loop_);
        return accepted;
    }

    void writePlayback(const QByteArray &pcm16) override
    {
        if (pcm16.isEmpty() || !loop_)
            return;
        pa_threaded_mainloop_lock(loop_);
        playQueue_.append(pcm16);
        flushPlaybackUnlocked();
        pa_threaded_mainloop_unlock(loop_);
    }

    void stopPlayback() override
    {
        if (!loop_)
            return;
        pa_threaded_mainloop_lock(loop_);
        stopPlaybackUnlocked();
        pa_threaded_mainloop_unlock(loop_);
    }

    void setPlaybackPaused(bool paused) override
    {
        if (!loop_)
            return;
        pa_threaded_mainloop_lock(loop_);
        if (playStream_) {
            pa_operation *op = pa_stream_cork(playStream_, paused ? 1 : 0, nullptr, nullptr);
            if (op)
                pa_operation_unref(op);
        }
        if (!paused)
            flushPlaybackUnlocked();
        pa_threaded_mainloop_unlock(loop_);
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

    QString resolveSource(const QString &label) const
    {
        const QString mapped = sourceForLabel_.value(label);
        if (!mapped.isEmpty())
            return mapped;
        if (label.isEmpty() || label == QStringLiteral("default"))
            return defaultMonitor_;
        if (label.endsWith(QStringLiteral(".monitor")))
            return label;
        return {};
    }

    void finishPendingPlayback()
    {
        if (!loop_)
            return;
        pa_threaded_mainloop_lock(loop_);
        openPlaybackUnlocked();
        pa_threaded_mainloop_unlock(loop_);
    }

    void openPlaybackUnlocked()
    {
        if (!playPending_ || !context_ || pa_context_get_state(context_) != PA_CONTEXT_READY || playStream_)
            return;
        pa_sample_spec spec{PA_SAMPLE_S16LE, uint32_t(playRate_), uint8_t(playChannels_)};
        playStream_ = pa_stream_new(context_, "Interview Copilot playback", &spec, nullptr);
        if (!playStream_) {
            playPending_ = false;
            QMetaObject::invokeMethod(this, [this] {
                emit captureError(QStringLiteral("Could not open playback to the default speakers or headphones."));
            }, Qt::QueuedConnection);
            return;
        }
        pa_stream_set_state_callback(playStream_, &PulseAudioCapture::playbackState, this);
        const int bytesPerSecond = playRate_ * playChannels_ * 2;
        pa_buffer_attr attr{};
        attr.maxlength = uint32_t(bytesPerSecond);
        attr.tlength = uint32_t(bytesPerSecond / 5);
        attr.prebuf = uint32_t(bytesPerSecond / 20);
        attr.minreq = uint32_t(bytesPerSecond / 20);
        attr.fragsize = uint32_t(-1);
        if (pa_stream_connect_playback(playStream_, nullptr, &attr, PA_STREAM_ADJUST_LATENCY, nullptr, nullptr) < 0) {
            pa_stream_unref(playStream_);
            playStream_ = nullptr;
            playPending_ = false;
            QMetaObject::invokeMethod(this, [this] {
                emit captureError(QStringLiteral("Could not play through the default speakers or headphones."));
            }, Qt::QueuedConnection);
            return;
        }
        playPending_ = false;
    }

    void flushPlaybackUnlocked()
    {
        if (!playStream_ || playQueue_.isEmpty() || pa_stream_get_state(playStream_) != PA_STREAM_READY)
            return;
        if (pa_stream_write(playStream_, playQueue_.constData(), size_t(playQueue_.size()), nullptr, 0, PA_SEEK_RELATIVE) == 0)
            playQueue_.clear();
    }

    static void playbackState(pa_stream *stream, void *userdata)
    {
        if (pa_stream_get_state(stream) != PA_STREAM_READY)
            return;
        static_cast<PulseAudioCapture *>(userdata)->flushPlaybackUnlocked();
    }

    void stopPlaybackUnlocked()
    {
        playPending_ = false;
        playQueue_.clear();
        if (!playStream_)
            return;
        pa_stream_disconnect(playStream_);
        pa_stream_unref(playStream_);
        playStream_ = nullptr;
    }

    static void contextState(pa_context *context, void *userdata)
    {
        auto *self = static_cast<PulseAudioCapture *>(userdata);
        const auto state = pa_context_get_state(context);
        if (state == PA_CONTEXT_READY) {
            self->listSourcesUnlocked();
            if (self->pendingStart_) {
                QMetaObject::invokeMethod(self, [self] { self->finishPendingStart(); }, Qt::QueuedConnection);
            }
            if (self->playPending_) {
                QMetaObject::invokeMethod(self, [self] { self->finishPendingPlayback(); }, Qt::QueuedConnection);
            }
        } else if (state == PA_CONTEXT_FAILED)
            QMetaObject::invokeMethod(self, [self] {
                emit self->captureError(QStringLiteral("PulseAudio connection failed."));
            }, Qt::QueuedConnection);
    }

    void finishPendingStart()
    {
        if (!loop_)
            return;
        pa_threaded_mainloop_lock(loop_);
        openStreamUnlocked();
        pa_threaded_mainloop_unlock(loop_);
    }

    void openStreamUnlocked()
    {
        if (!pendingStart_ || !context_ || pa_context_get_state(context_) != PA_CONTEXT_READY || stream_)
            return;
        pa_sample_spec spec{PA_SAMPLE_S16LE, 48000, 1};
        stream_ = pa_stream_new(context_, "Interview Copilot capture", &spec, nullptr);
        if (!stream_) {
            pendingStart_ = false;
            QMetaObject::invokeMethod(this, [this] {
                emit captureError(QStringLiteral("Could not open the selected audio source."));
            }, Qt::QueuedConnection);
            return;
        }
        pa_stream_set_read_callback(stream_, &PulseAudioCapture::readCallback, this);
        pa_stream_set_state_callback(stream_, &PulseAudioCapture::streamState, this);
        const QString resolved = resolveSource(pendingSource_);
        if (resolved.isEmpty()) {
            pa_stream_unref(stream_);
            stream_ = nullptr;
            if (!devices_.isEmpty() || !defaultMonitor_.isEmpty()) {
                pendingStart_ = false;
                QMetaObject::invokeMethod(this, [this] {
                    emit captureError(QStringLiteral("Choose a PC output. Microphone inputs are not used."));
                }, Qt::QueuedConnection);
            }
            return;
        }
        const QByteArray name = resolved.toUtf8();
        if (pa_stream_connect_record(stream_, name.constData(), nullptr, PA_STREAM_ADJUST_LATENCY) < 0) {
            pa_stream_unref(stream_);
            stream_ = nullptr;
            pendingStart_ = false;
            QMetaObject::invokeMethod(this, [this] {
                emit captureError(QStringLiteral("Could not open the selected audio source."));
            }, Qt::QueuedConnection);
            return;
        }
        pendingStart_ = false;
        QMetaObject::invokeMethod(this, [this] {
            emit captureState(QStringLiteral("listening"));
        }, Qt::QueuedConnection);
    }

    void listSourcesUnlocked()
    {
        devices_.clear();
        sourceForLabel_.clear();
        defaultMonitor_.clear();
        pa_operation *op = pa_context_get_server_info(context_, &PulseAudioCapture::serverInfo, this);
        if (op)
            pa_operation_unref(op);
    }

    static void serverInfo(pa_context *context, const pa_server_info *info, void *userdata)
    {
        auto *self = static_cast<PulseAudioCapture *>(userdata);
        self->defaultSinkName_ = info && info->default_sink_name ? QString::fromUtf8(info->default_sink_name) : QString();
        pa_operation *op = pa_context_get_sink_info_list(context, &PulseAudioCapture::sinkInfo, self);
        if (op)
            pa_operation_unref(op);
    }

    static void sinkInfo(pa_context *, const pa_sink_info *info, int eol, void *userdata)
    {
        auto *self = static_cast<PulseAudioCapture *>(userdata);
        if (eol) {
            if (self->pendingStart_) {
                QMetaObject::invokeMethod(self, [self] { self->finishPendingStart(); }, Qt::QueuedConnection);
            }
            QMetaObject::invokeMethod(self, [self] { emit self->devicesChanged(); }, Qt::QueuedConnection);
            return;
        }
        if (!info || !info->monitor_source_name)
            return;
        const QString description = info->description && info->description[0]
                                        ? QString::fromUtf8(info->description)
                                        : QString::fromUtf8(info->name);
        QString label = QStringLiteral("PC output — ") + description;
        if (self->sourceForLabel_.contains(label))
            label += QStringLiteral(" (") + QString::fromUtf8(info->name) + QLatin1Char(')');
        const QString monitor = QString::fromUtf8(info->monitor_source_name);
        self->sourceForLabel_.insert(label, monitor);
        if (QString::fromUtf8(info->name) == self->defaultSinkName_) {
            self->defaultMonitor_ = monitor;
            self->devices_.push_front(label);
        } else {
            self->devices_.push_back(label);
        }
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
    QHash<QString, QString> sourceForLabel_;
    QString pendingSource_;
    QString defaultSinkName_;
    QString defaultMonitor_;
    bool pendingStart_ = false;
    QByteArray playQueue_;
    int playRate_ = 48000;
    int playChannels_ = 2;
    bool playPending_ = false;
    pa_stream *playStream_ = nullptr;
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
