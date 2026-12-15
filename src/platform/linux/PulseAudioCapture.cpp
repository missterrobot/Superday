#include "platform/common/AudioCapture.h"

#include "audio/AudioConvert.h"

#include <QHash>
#include <QTimer>

#include <atomic>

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
    explicit PulseAudioCapture(QObject *parent = nullptr, bool microphone=false)
        : AudioCaptureService(parent), microphone_(microphone)
    {
        loop_ = pa_threaded_mainloop_new();
        pa_threaded_mainloop_start(loop_);
        zoomPoll_.setInterval(300);
        connect(&zoomPoll_, &QTimer::timeout, this, [this] {
            pa_threaded_mainloop_lock(loop_);
            scanZoomUnlocked();
            pa_threaded_mainloop_unlock(loop_);
        });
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

    AudioCaptureService *createMicrophone(QObject *parent) override {
        return new PulseAudioCapture(parent,true);
    }

    void refreshDevices() override
    {
        ensureContext();
        if (microphone_) {
            pa_threaded_mainloop_lock(loop_);
            if (context_ && pa_context_get_state(context_) == PA_CONTEXT_READY && !stream_)
                listSourcesUnlocked();
            pa_threaded_mainloop_unlock(loop_);
        }
    }

    QStringList devices() const override
    {
        pa_threaded_mainloop_lock(loop_);
        auto result = devices_;
        pa_threaded_mainloop_unlock(loop_);
        if (!microphone_)
            result.append(zoomLabel());
        return result;
    }

    void start(const QString &source) override
    {
        stop();
        if (!loop_)
            return;
        pa_threaded_mainloop_lock(loop_);
        zoomOnly_ = !microphone_ && source == zoomLabel();
        if (zoomOnly_) {
            zoomPoll_.start();
            postState(QStringLiteral("waiting-zoom"));
        }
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
        const bool hadCapture = stream_ != nullptr || zoomOnly_;
        zoomPoll_.stop();
        ++captureId_;
        zoomOnly_ = false;
        zoomIndex_ = PA_INVALID_INDEX;
        pendingSource_.clear();
        closeInputUnlocked();
        pa_threaded_mainloop_unlock(loop_);
        if (hadCapture)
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
        context_ = pa_context_new(pa_threaded_mainloop_get_api(loop_), "Superday");
        pa_context_set_state_callback(context_, &PulseAudioCapture::contextState, this);
        pa_context_connect(context_, nullptr, PA_CONTEXT_NOFLAGS, nullptr);
        pa_threaded_mainloop_unlock(loop_);
    }

    QString resolveSource(const QString &label) const
    {
        const QString mapped = sourceForLabel_.value(label);
        if (microphone_ || !mapped.isEmpty())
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
        playStream_ = pa_stream_new(context_, "Superday playback", &spec, nullptr);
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

    static QString zoomLabel() { return QStringLiteral("Zoom only"); }

    void postState(const QString &state)
    {
        QMetaObject::invokeMethod(this, [this, state, id = captureId_.load()] {
            if (captureId_ == id)
                emit captureState(state);
        }, Qt::QueuedConnection);
    }

    void closeInputUnlocked()
    {
        if (!stream_)
            return;
        pa_stream_set_read_callback(stream_, nullptr, nullptr);
        pa_stream_set_state_callback(stream_, nullptr, nullptr);
        pa_stream_disconnect(stream_);
        pa_stream_unref(stream_);
        stream_ = nullptr;
    }

    // PulseAudio's monitor-stream targets one playback stream, even when
    // Firefox and Zoom are using the same headphones. Never fall back to a mix.
    void scanZoomUnlocked()
    {
        if (!zoomOnly_ || scanning_ || !context_ || pa_context_get_state(context_) != PA_CONTEXT_READY)
            return;
        zoomCandidates_.clear();
        auto *op = pa_context_get_sink_input_info_list(context_, &PulseAudioCapture::zoomInput, this);
        if (op) {
            scanning_ = true;
            pa_operation_unref(op);
        }
    }

    static void zoomInput(pa_context *, const pa_sink_input_info *info, int eol, void *userdata)
    {
        auto *self = static_cast<PulseAudioCapture *>(userdata);
        if (eol)
            self->scanning_ = false;
        if (!self->zoomOnly_)
            return;
        if (!eol) {
            if (!info || !info->proplist || info->corked)
                return;
            const auto prop = [info](const char *key) {
                return QByteArray(pa_proplist_gets(info->proplist, key)).toLower();
            };
            const auto binary = prop(PA_PROP_APPLICATION_PROCESS_BINARY);
            if (binary == "firefox" || prop(PA_PROP_APPLICATION_NAME).contains("firefox"))
                return;
            if (binary == "zoom" || binary == "zoom.real" || prop(PA_PROP_APPLICATION_ID) == "us.zoom.zoom"
                || prop("flatpak.app-id") == "us.zoom.zoom")
                self->zoomCandidates_.append(info->index);
            return;
        }
        const auto &ids = self->zoomCandidates_;
        // Keep the selected conference stream stable if Zoom also plays a chime.
        if (eol > 0 && self->stream_ && ids.contains(self->zoomIndex_)
            && PA_STREAM_IS_GOOD(pa_stream_get_state(self->stream_)))
            return;
        if (self->stream_) {
            ++self->captureId_;
            self->closeInputUnlocked();
            self->zoomIndex_ = PA_INVALID_INDEX;
            self->postState(QStringLiteral("waiting-zoom"));
        }
        if (eol < 0 || ids.size() != 1)
            return;
        self->zoomIndex_ = ids.first();
        self->pendingStart_ = true;
        self->openStreamUnlocked();
    }

    void openStreamUnlocked()
    {
        if (!pendingStart_ || !context_ || pa_context_get_state(context_) != PA_CONTEXT_READY || stream_)
            return;
        if (zoomOnly_ && zoomIndex_ == PA_INVALID_INDEX) {
            scanZoomUnlocked();
            return;
        }
        pa_sample_spec spec{PA_SAMPLE_S16LE, 48000, 1};
        stream_ = pa_stream_new(context_, "Superday capture", &spec, nullptr);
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
        if (!zoomOnly_ && resolved.isEmpty()) {
            pa_stream_unref(stream_);
            stream_ = nullptr;
            if (microphone_ || !devices_.isEmpty() || !defaultMonitor_.isEmpty()) {
                pendingStart_ = false;
                QMetaObject::invokeMethod(this, [this] {
                    emit captureError(microphone_ ? QStringLiteral("The selected microphone is unavailable.") : QStringLiteral("Choose a PC output."));
                }, Qt::QueuedConnection);
            }
            return;
        }
        const QByteArray name = resolved.toUtf8();
        const pa_buffer_attr zoomBuffer{UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX, 3840};
        const bool failed = zoomOnly_
            ? pa_stream_set_monitor_stream(stream_, zoomIndex_) < 0
                || pa_stream_connect_record(stream_, nullptr, &zoomBuffer, PA_STREAM_DONT_MOVE) < 0
            : microphone_ ? pa_stream_connect_record(stream_, name.constData(), &zoomBuffer, PA_STREAM_DONT_MOVE) < 0
            : pa_stream_connect_record(stream_, name.constData(), nullptr, PA_STREAM_ADJUST_LATENCY) < 0;
        if (failed) {
            pa_stream_unref(stream_);
            stream_ = nullptr;
            pendingStart_ = false;
            QMetaObject::invokeMethod(this, [this] {
                emit captureError(QStringLiteral("Could not open the selected audio source."));
            }, Qt::QueuedConnection);
            return;
        }
        pendingStart_ = false;
    }

    void listSourcesUnlocked()
    {
        devices_.clear();
        sourceForLabel_.clear();
        defaultMonitor_.clear();
        pa_operation *op = microphone_ ? pa_context_get_source_info_list(context_, &PulseAudioCapture::micInfo, this)
                                      : pa_context_get_server_info(context_, &PulseAudioCapture::serverInfo, this);
        if (op)
            pa_operation_unref(op);
    }

    static void micInfo(pa_context *, const pa_source_info *info, int eol, void *userdata) {
        auto *self = static_cast<PulseAudioCapture *>(userdata);
        if (eol) {
            QMetaObject::invokeMethod(self, [self] {emit self->devicesChanged();}, Qt::QueuedConnection);
            return;
        }
        if (!info || !info->name || info->monitor_of_sink != PA_INVALID_INDEX) return;
        const auto name=QString::fromUtf8(info->name);
        if (name.endsWith(".monitor")) return;
        auto label=info->description ? QString::fromUtf8(info->description) : name;
        if (self->sourceForLabel_.contains(label)) label+=" · "+name;
        self->sourceForLabel_.insert(label, name);
        self->devices_.append(label);
    }

    static void serverInfo(pa_context *context, const pa_server_info *info, void *userdata)
    {
        auto *self = static_cast<PulseAudioCapture *>(userdata);
        self->defaultSinkName_ =
            info && info->default_sink_name ? QString::fromUtf8(info->default_sink_name) : QString();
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
        if (pa_stream_get_state(stream) == PA_STREAM_READY) {
            self->postState(QStringLiteral("listening"));
        } else if (pa_stream_get_state(stream) == PA_STREAM_FAILED && !self->zoomOnly_) {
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
        auto stamp = clockMs();
        pa_usec_t latency = 0;
        int negative = 0;
        if (pa_stream_get_latency(stream, &latency, &negative) == 0 && !negative)
            stamp -= qMin<qint64>(latency / 1000, 2000);
        if (self->microphone_ && self->queued_.load() >= 64) {
            if (!self->overrun_) {
                self->overrun_ = true;
                QMetaObject::invokeMethod(
                    self,
                    [self, id = self->captureId_.load()] {
                        if (id == self->captureId_)
                            emit self->captureOverrun();
                    },
                    Qt::QueuedConnection);
            }
            return;
        }
        self->overrun_ = false;
        if (self->microphone_)
            ++self->queued_;
        const QByteArray converted = AudioConvert::toPcm16Mono(pcm, format, 24000);
        const float level = AudioConvert::rmsLevel(converted);
        QMetaObject::invokeMethod(
            self,
            [self, converted, level, stamp, id = self->captureId_.load()] {
                if (self->microphone_)
                    --self->queued_;
                if (id != self->captureId_)
                    return;
                emit self->levelChanged(level);
                self->packetTime_ = stamp;
                emit self->pcmReady(converted);
            },
            Qt::QueuedConnection);
    }

    const bool microphone_;
    bool overrun_ = false;
    std::atomic_int queued_{0};
    QTimer zoomPoll_;
    bool zoomOnly_ = false;
    bool scanning_ = false;
    uint32_t zoomIndex_ = PA_INVALID_INDEX;
    QList<uint32_t> zoomCandidates_;
    std::atomic<unsigned> captureId_{0};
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
