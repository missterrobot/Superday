#include "audio/AudioConvert.h"

#include <QtMath>
#include <cstring>

namespace ic {

QByteArray AudioConvert::toPcm16Mono(const QByteArray &input, AudioFormat from, int targetRate)
{
    if (from.channels < 1 || from.sampleRate < 1)
        return {};
    const int bytesPerSample = from.encoding == AudioFormat::Encoding::F32LE ? 4 : 2;
    const int frameBytes = bytesPerSample * from.channels;
    if (input.size() < frameBytes)
        return {};
    const int frames = input.size() / frameBytes;
    QVector<float> mono(frames);
    if (from.encoding == AudioFormat::Encoding::F32LE) {
        const auto *samples = reinterpret_cast<const float *>(input.constData());
        for (int i = 0; i < frames; ++i) {
            float sum = 0;
            for (int c = 0; c < from.channels; ++c)
                sum += samples[i * from.channels + c];
            mono[i] = sum / float(from.channels);
        }
    } else {
        const auto *samples = reinterpret_cast<const qint16 *>(input.constData());
        for (int i = 0; i < frames; ++i) {
            int sum = 0;
            for (int c = 0; c < from.channels; ++c)
                sum += samples[i * from.channels + c];
            mono[i] = float(sum) / float(from.channels) / 32768.f;
        }
    }
    const double ratio = double(targetRate) / double(from.sampleRate);
    const int outFrames = qMax(1, int(std::round(frames * ratio)));
    QByteArray out(outFrames * 2, Qt::Uninitialized);
    auto *dst = reinterpret_cast<qint16 *>(out.data());
    for (int i = 0; i < outFrames; ++i) {
        const double position = i / ratio;
        const int left = qBound(0, int(position), frames - 1);
        const int right = qMin(frames - 1, left + 1);
        const float frac = float(position - left);
        const float sample = mono[left] * (1.f - frac) + mono[right] * frac;
        const int value = qBound(-32768, int(sample * 32767.f), 32767);
        dst[i] = qint16(value);
    }
    return out;
}

float AudioConvert::rmsLevel(const QByteArray &pcm16)
{
    if (pcm16.size() < 2)
        return 0;
    const auto *samples = reinterpret_cast<const qint16 *>(pcm16.constData());
    const int count = pcm16.size() / 2;
    double sum = 0;
    for (int i = 0; i < count; ++i) {
        const double v = samples[i] / 32768.0;
        sum += v * v;
    }
    return float(std::sqrt(sum / count));
}

bool AudioConvert::isSilence(const QByteArray &pcm16, float threshold)
{
    return rmsLevel(pcm16) < threshold;
}

AudioBuffer::AudioBuffer(int maxBytes)
    : maxBytes_(maxBytes)
{
}

void AudioBuffer::append(const QByteArray &pcm)
{
    data_.append(pcm);
    if (data_.size() > maxBytes_)
        data_.remove(0, data_.size() - maxBytes_);
}

QByteArray AudioBuffer::take(int maxBytes)
{
    const int n = qMin(maxBytes, data_.size());
    const QByteArray out = data_.left(n);
    data_.remove(0, n);
    return out;
}

void AudioBuffer::clear()
{
    data_.clear();
}

}  // namespace ic
