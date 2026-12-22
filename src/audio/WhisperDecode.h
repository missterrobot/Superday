#pragma once

#include <QStringList>
#include <QVector>
#include <QThread>
#include <atomic>
#include <whisper.h>

namespace ic {

// The same language, prompt, sampling policy and segment handling on both engines.
inline bool decodeSpeech(whisper_context *context, const QVector<float> &samples, const QByteArray &prompt,
                         QStringList &segments, bool quick = false, const std::atomic_bool *interrupt = nullptr,
                         bool background = false, bool pause = false)
{
    auto params = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
    params.print_progress = false;
    params.print_realtime = false;
    params.print_timestamps = false;
    params.no_context = true;
    params.no_timestamps = quick;
    params.single_segment = quick;
    params.temperature_inc = 0.0f;
    params.language = "en";
    params.initial_prompt = prompt.constData();
    params.n_threads = background ? 2 : qBound(2, QThread::idealThreadCount() / 2, 8);
    if (quick)
        params.max_tokens = 12 + int(samples.size() / 2000);
    if (quick || pause) {
        // A pause can end a real turn, so keep all segments and tokens.
        // Only shorten unused encoder padding (20 ms per position).
        const int positions = int((samples.size() + 319) / 320) + 125;
        const int aligned = ((positions + 31) / 32) * 32;
        if (aligned < whisper_n_audio_ctx(context))
            params.audio_ctx = aligned;
    }
    if (interrupt) {
        params.abort_callback_user_data = const_cast<std::atomic_bool *>(interrupt);
        params.abort_callback = [](void *flag) { return static_cast<std::atomic_bool *>(flag)->load(); };
    }
    if (whisper_full(context, params, samples.constData(), int(samples.size())) != 0)
        return false;
    for (int i = 0; i < whisper_full_n_segments(context); ++i) {
        if (const char *piece = whisper_full_get_segment_text(context, i))
            segments.append(QString::fromUtf8(piece));
    }
    return true;
}

} // namespace ic
