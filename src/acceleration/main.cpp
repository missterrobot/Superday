#include "acceleration/Protocol.h"
#include "audio/WhisperDecode.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <ggml-backend.h>
#include <cstdio>
#include <memory>
#ifdef Q_OS_WIN
#include "platform/windows/BinaryPipes.h"
#endif

namespace {
using namespace ic::acceleration;

QByteArray receive()
{
    QByteArray header(8, Qt::Uninitialized);
    if (std::fread(header.data(), 1, 8, stdin) != 8)
        return {};
    const auto size = packetSize(header);
    QByteArray data(size, Qt::Uninitialized);
    if (std::fread(data.data(), 1, size, stdin) != size)
        return {};
    return data;
}

bool sendPacket(const QByteArray &data)
{
    const auto bytes = frame(data);
    return std::fwrite(bytes.constData(), 1, bytes.size(), stdout) == size_t(bytes.size())
        && std::fflush(stdout) == 0;
}
} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
#ifdef Q_OS_WIN
    useBinaryPipes();
#endif
    const auto model = receive();
    if (model.isEmpty())
        return 1;

    // Match Whisper's ordering, which includes integrated GPUs in its index.
    // Prefer CPU over taking system RAM on integrated-only machines.
    int index = 0;
    int selected = -1;
    size_t bestFree = 0;
    QByteArray description;
    for (size_t i = 0; i < ggml_backend_dev_count(); ++i) {
        auto device = ggml_backend_dev_get(i);
        const auto kind = ggml_backend_dev_type(device);
        if (kind != GGML_BACKEND_DEVICE_TYPE_GPU && kind != GGML_BACKEND_DEVICE_TYPE_IGPU)
            continue;
        if (kind == GGML_BACKEND_DEVICE_TYPE_GPU) {
            size_t free = 0, total = 0;
            ggml_backend_dev_memory(device, &free, &total);
            if (selected < 0 || free > bestFree) {
                selected = index;
                bestFree = free;
                description = QByteArray(ggml_backend_reg_name(ggml_backend_dev_backend_reg(device)))
                    + " (" + ggml_backend_dev_description(device) + ")";
            }
        }
        ++index;
    }
    if (selected < 0) {
        sendPacket("unavailable");
        return 2;
    }
    auto params = whisper_context_default_params();
    params.use_gpu = true;
    params.gpu_device = selected;
    std::unique_ptr<whisper_context, decltype(&whisper_free)> context(
        whisper_init_from_file_with_params(model.constData(), params), whisper_free);
    if (!context || !sendPacket("ready:" + description))
        return 3;
    for (;;) {
        const auto packet = receive();
        if (packet.isEmpty())
            return 0;
        QDataStream stream(packet);
        quint32 count = 0;
        stream >> count;
        if (count < 8000 || count > ic::acceleration::maxSamples)
            return 4;
        QVector<float> audio(count);
        const int bytes = int(count * sizeof(float));
        if (stream.readRawData(reinterpret_cast<char *>(audio.data()), bytes) != bytes)
            return 4;
        const auto prompt = packet.mid(4 + bytes);
        QStringList segments;
        if (!ic::decodeSpeech(context.get(), audio, prompt, segments))
            return 5;
        if (!sendPacket(QJsonDocument(QJsonArray::fromStringList(segments)).toJson(QJsonDocument::Compact)))
            return 6;
    }
}
