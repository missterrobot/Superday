#include "transcription/LiveWhisper.h"

#include "audio/AudioConvert.h"
#include "transcription/TranscriptReconciler.h"

namespace ic {
namespace {
constexpr int examplePause = LiveWhisper::rate * 8 / 10;
}

void LiveWhisper::addSamples(const QByteArray &pcm)
{
    const auto *data = reinterpret_cast<const qint16 *>(pcm.constData());
    for (qsizetype i = 0; i < pcm.size() / 2; ++i)
        samples_.append(data[i] / 32768.f);
}

bool LiveWhisper::append(const QByteArray &pcm, qint64 endSample, bool example)
{
    const int count = int(pcm.size() / 2);
    if (!count)
        return false;
    example_ = example;
    const bool silent = AudioConvert::isSilence(pcm);
    if (!active()) {
        if (silent) {
            // Keep soft consonants just before the first frame above the gate.
            preroll_.append(pcm);
            constexpr int maxBytes = rate * 2 / 4;
            if (preroll_.size() > maxBytes)
                preroll_.remove(0, preroll_.size() - maxBytes);
            return false;
        }
        addSamples(preroll_);
        leading_ = int(samples_.size());
        preroll_.clear();
    } else if (example && !silent && quiet_ >= examplePause
               && samples_.size() - leading_ - quiet_ >= rate) {
        // A recorded list can start another question before the live silence
        // timeout. Decode at the pause and let the text decide completeness.
        // Leave any additional quiet audio as the next question's lead-in.
        freeze(qMin(rate / 4, quiet_ - examplePause), true);
    } else if (!silent && samples_.size() >= rate * 20 && quiet_ >= rate * 3 / 10) {
        // At the end of a natural pause, freeze before the new word. Keep
        // 250 ms of lead-in without re-decoding the prior clause as speech.
        freeze(rate / 4);
    }
    end_ = endSample;
    addSamples(pcm);
    quiet_ = silent ? quiet_ + count : 0;
    // Count samples, not rounded packet durations. Wait out an existing pause
    // before splitting long questions inside Whisper's 30-second context.
    if (quiet_ >= endpointMs * rate / 1000)
        finish();
    else if (samples_.size() >= rate * 24 && !silent)
        freeze(rate);
    return !silent;
}

void LiveWhisper::freeze(int overlap, bool pause)
{
    const bool endpoint = !pause && overlap == 0;
    // Use consistent trailing padding for lists. Variable amounts of silence
    // can cause Whisper to stop at the first clause of a spoken question.
    const int trim = pause ? quiet_ - examplePause : 0;
    finals_.enqueue({trim ? samples_.first(samples_.size() - trim) : samples_, end_ - samples_.size(),
                     end_ - trim, true, endpoint, example_, pause});
    samples_ = endpoint ? QVector<float>() : samples_.last(overlap);
    leading_ = int(samples_.size());
    lastPreview_ = 0;
    previewWords_ = 0;
    if (endpoint)
        quiet_ = 0;
}

void LiveWhisper::finish()
{
    if (active())
        freeze(0);
    preroll_.clear();
}

void LiveWhisper::reset()
{
    *this = LiveWhisper{};
}

std::optional<LiveWhisper::Window> LiveWhisper::take()
{
    if (hasFinal())
        return finals_.dequeue();
    const int spoken = int(samples_.size()) - quiet_ - leading_;
    if (spoken <= lastPreview_)
        return {};
    // One trailing update during the pause covers short replies and the last
    // words of a question. Do not spend the whole pause decoding silence.
    const bool tail = quiet_ >= rate / 4 && quiet_ < rate && spoken >= rate / 4;
    if (!tail && (quiet_ || spoken - lastPreview_ < (lastPreview_ ? previewStep_ : rate * 9 / 10)))
        return {};
    lastPreview_ = spoken;
    return Window{samples_, end_ - samples_.size(), end_, false, false, example_, false};
}

void LiveWhisper::previewFinished(qint64 elapsedMs)
{
    // Allow time for the UI, capture and other applications on a slow CPU.
    const int target = int(qBound(qint64(750), elapsedMs * 3 / 2, qint64(4000))) * rate / 1000;
    previewStep_ = qMax(target, (3 * previewStep_ + target) / 4);
}

bool LiveWhisper::acceptPreview(const QString &text)
{
    if (text.isEmpty() || TranscriptReconciler::loopingPreview(text))
        return false;
    // Partial decodes occasionally stop at the first pause, even though a
    // previous preview of this same window already contained the next clause.
    const int words = int(text.simplified().count(QLatin1Char(' '))) + 1;
    if (words + qMax(2, previewWords_ / 4) < previewWords_)
        return false;
    previewWords_ = qMax(words, previewWords_);
    return true;
}

} // namespace ic
