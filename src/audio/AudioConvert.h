#pragma once

#include <QByteArray>
#include <QVector>

namespace ic {

struct AudioFormat {
    enum class Encoding { S16LE, F32LE };

    int sampleRate = 48000;
    int channels = 1;
    Encoding encoding = Encoding::S16LE;
};

class AudioConvert {
public:
    static QByteArray toPcm16Mono(const QByteArray &input, AudioFormat from, int targetRate);
    static float rmsLevel(const QByteArray &pcm16);
    static bool isSilence(const QByteArray &pcm16, float threshold = 0.012f);
};

class AudioBuffer {
public:
    explicit AudioBuffer(int maxBytes = 48000 * 2 * 4);
    void append(const QByteArray &pcm);
    QByteArray take(int maxBytes);
    QByteArray snapshot() const { return data_; }
    int size() const { return data_.size(); }
    void clear();

private:
    QByteArray data_;
    int maxBytes_;
};

}  // namespace ic
