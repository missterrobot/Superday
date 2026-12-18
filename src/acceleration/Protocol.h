#pragma once

#include <QByteArray>
#include <QDataStream>
#include <QIODevice>
#include <QVector>

namespace ic::acceleration {

// Local stdin/stdout only. A mismatched helper must fail before receiving audio.
constexpr quint32 protocol = 0x53444101;
constexpr quint32 maxPacket = 4 * 1024 * 1024;
constexpr int maxSamples = 30 * 16000;

inline QByteArray frame(const QByteArray &payload)
{
    QByteArray bytes;
    QDataStream stream(&bytes, QIODevice::WriteOnly);
    stream << protocol << quint32(payload.size());
    bytes.append(payload);
    return bytes;
}

inline quint32 packetSize(const QByteArray &header)
{
    if (header.size() != 8)
        return 0;
    QDataStream stream(header);
    quint32 magic, size;
    stream >> magic >> size;
    return magic == protocol && size <= maxPacket ? size : 0;
}

} // namespace ic::acceleration
