#pragma once

#include <QByteArray>
#include <QQueue>
#include <QString>
#include <QVector>
#include <optional>

namespace ic {

// One producer on the capture thread. A decoder takes a snapshot only when idle.
// Final windows are ordered and lossless. Previews are never queued.
class LiveWhisper {
public:
    static constexpr int rate = 16000;
    static constexpr int endpointMs = 2000;
    static constexpr int pauseProbeMs = 220;
    struct Window {
        QVector<float> samples;
        qint64 firstSample;
        qint64 endSample;
        bool final;
        bool endpoint;
        bool example;
        bool pause;
        qint64 probeVoiceEnd = -1;
    };

    // PCM16 mono. endSample is the exclusive stream position, including silence.
    // Returns whether this packet was above the voice threshold.
    bool append(const QByteArray &pcm, qint64 endSample, bool example = false);
    void finish();
    void reset();
    bool active() const { return !samples_.isEmpty(); }
    bool hasFinal() const { return !finals_.isEmpty(); }
    std::optional<Window> take(int deviceIdleMs = -1);
    int quietMs() const { return quiet_ * 1000 / rate; }
    bool stillPaused(qint64 voiceEnd) const;
    bool queuedProbe(qint64 voiceEnd) const;
    bool commitPause(qint64 voiceEnd);
    void previewFinished(qint64 elapsedMs);
    bool acceptPreview(const QString &text);

private:
    void freeze(int overlap, bool pause = false);
    void addSamples(const QByteArray &pcm);
    QQueue<Window> finals_;
    QVector<float> samples_;
    QByteArray preroll_;
    qint64 end_ = 0;
    qint64 probedEnd_ = -1;
    bool example_ = false;
    int quiet_ = 0;
    int leading_ = 0;
    int lastPreview_ = 0;
    int previewWords_ = 0;
    int previewStep_ = rate * 3 / 4;
};

} // namespace ic
