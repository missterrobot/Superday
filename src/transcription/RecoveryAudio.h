#pragma once

#include "audio/AudioConvert.h"

namespace ic {

// Local playback and device capture alternate during a live session. Never
// splice them together or let an idle device overwrite a paused question.
class RecoveryAudio {
public:
    struct Snapshot {
        QByteArray audio;
        qint64 endSample;
    };

    void appendExample(const QByteArray &mono, qint64 endSample)
    {
        example_.append(mono);
        exampleEnd_ = endSample;
        device_.clear();
        deviceVoiced_ = false;
    }

    void appendDevice(const QByteArray &mono, bool voiced)
    {
        device_.append(mono);
        deviceVoiced_ |= voiced;
    }

    bool available() const
    {
        return device_.size() >= minBytes || example_.size() >= minBytes;
    }

    Snapshot snapshot(qint64 now) const
    {
        if (example_.size() >= minBytes && (!deviceVoiced_ || device_.size() < minBytes))
            return {example_.snapshot(), exampleEnd_};
        return {device_.snapshot(), now};
    }

    void clear()
    {
        device_.clear();
        deviceVoiced_ = false;
        example_.clear();
        exampleEnd_ = 0;
    }

private:
    static constexpr int bytesPerSecond = 16000 * 2; // mono PCM16
    static constexpr int minBytes = bytesPerSecond / 2;
    AudioBuffer device_{15 * bytesPerSecond};
    AudioBuffer example_{15 * bytesPerSecond};
    qint64 exampleEnd_ = 0;
    bool deviceVoiced_ = false;
};

} // namespace ic
