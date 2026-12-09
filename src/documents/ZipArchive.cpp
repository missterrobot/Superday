#include "documents/ZipArchive.h"

#include <QDataStream>
#include <zlib.h>

#include <cstring>

namespace ic {
namespace {

quint32 read32(const QByteArray &b, int offset)
{
    const auto *p = reinterpret_cast<const unsigned char *>(b.constData() + offset);
    return quint32(p[0]) | (quint32(p[1]) << 8) | (quint32(p[2]) << 16) | (quint32(p[3]) << 24);
}

quint16 read16(const QByteArray &b, int offset)
{
    const auto *p = reinterpret_cast<const unsigned char *>(b.constData() + offset);
    return quint16(p[0]) | (quint16(p[1]) << 8);
}

void write16(QByteArray &b, quint16 v)
{
    b.append(char(v & 0xff));
    b.append(char((v >> 8) & 0xff));
}

void write32(QByteArray &b, quint32 v)
{
    b.append(char(v & 0xff));
    b.append(char((v >> 8) & 0xff));
    b.append(char((v >> 16) & 0xff));
    b.append(char((v >> 24) & 0xff));
}

QByteArray inflateRaw(const QByteArray &input, int uncompressedSize, QString *error)
{
    if (uncompressedSize < 0 || uncompressedSize > 32 * 1024 * 1024) {
        if (error)
            *error = QStringLiteral("Compressed entry is an unexpected size.");
        return {};
    }
    QByteArray out(uncompressedSize, Qt::Uninitialized);
    z_stream stream{};
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(input.constData()));
    stream.avail_in = uInt(input.size());
    stream.next_out = reinterpret_cast<Bytef *>(out.data());
    stream.avail_out = uInt(out.size());
    if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
        if (error)
            *error = QStringLiteral("Could not initialize inflate.");
        return {};
    }
    const int rc = inflate(&stream, Z_FINISH);
    inflateEnd(&stream);
    if (rc != Z_STREAM_END) {
        if (error)
            *error = QStringLiteral("Could not decompress the document entry.");
        return {};
    }
    out.resize(int(stream.total_out));
    return out;
}

}  // namespace

QByteArray ZipArchive::readFile(const QByteArray &zipBytes, const QString &name, QString *error)
{
    int eocd = -1;
    const int minEocd = int(zipBytes.size()) - 22;
    const int scanFrom = qMax(0, int(zipBytes.size()) - (22 + 65535));
    for (int i = minEocd; i >= scanFrom; --i) {
        if (read32(zipBytes, i) == 0x06054b50) {
            eocd = i;
            break;
        }
    }
    if (eocd < 0) {
        if (error)
            *error = QStringLiteral("The file is not a zip archive.");
        return {};
    }
    const quint16 count = read16(zipBytes, eocd + 10);
    const quint32 cdOffset = read32(zipBytes, eocd + 16);
    int cursor = int(cdOffset);
    const QByteArray wanted = name.toUtf8();
    for (quint16 n = 0; n < count; ++n) {
        if (cursor + 46 > zipBytes.size() || read32(zipBytes, cursor) != 0x02014b50) {
            if (error)
                *error = QStringLiteral("The zip central directory is truncated.");
            return {};
        }
        const quint16 method = read16(zipBytes, cursor + 10);
        const quint32 compSize = read32(zipBytes, cursor + 20);
        const quint32 uncompSize = read32(zipBytes, cursor + 24);
        const quint16 nameLen = read16(zipBytes, cursor + 28);
        const quint16 extraLen = read16(zipBytes, cursor + 30);
        const quint16 commentLen = read16(zipBytes, cursor + 32);
        const quint32 localOffset = read32(zipBytes, cursor + 42);
        const QByteArray entryName = zipBytes.mid(cursor + 46, nameLen);
        cursor += 46 + nameLen + extraLen + commentLen;
        if (entryName != wanted)
            continue;
        if (int(localOffset) + 30 > zipBytes.size() || read32(zipBytes, int(localOffset)) != 0x04034b50) {
            if (error)
                *error = QStringLiteral("The zip local header is missing.");
            return {};
        }
        const quint16 localName = read16(zipBytes, int(localOffset) + 26);
        const quint16 localExtra = read16(zipBytes, int(localOffset) + 28);
        const int dataStart = int(localOffset) + 30 + localName + localExtra;
        const QByteArray payload = zipBytes.mid(dataStart, int(compSize));
        if (method == 0)
            return payload;
        if (method == 8)
            return inflateRaw(payload, int(uncompSize), error);
        if (error)
            *error = QStringLiteral("Unsupported zip compression method.");
        return {};
    }
    if (error)
        *error = QStringLiteral("The archive does not contain %1.").arg(name);
    return {};
}

QByteArray ZipArchive::build(const QHash<QString, QByteArray> &files)
{
    QByteArray out;
    QByteArray central;
    quint16 count = 0;
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        const QByteArray name = it.key().toUtf8();
        const QByteArray data = it.value();
        const quint32 offset = quint32(out.size());
        write32(out, 0x04034b50);
        write16(out, 20);
        write16(out, 0);
        write16(out, 0);
        write16(out, 0);
        write16(out, 0);
        write32(out, 0);
        write32(out, quint32(data.size()));
        write32(out, quint32(data.size()));
        write16(out, quint16(name.size()));
        write16(out, 0);
        out.append(name);
        out.append(data);

        write32(central, 0x02014b50);
        write16(central, 20);
        write16(central, 20);
        write16(central, 0);
        write16(central, 0);
        write16(central, 0);
        write16(central, 0);
        write32(central, 0);
        write32(central, quint32(data.size()));
        write32(central, quint32(data.size()));
        write16(central, quint16(name.size()));
        write16(central, 0);
        write16(central, 0);
        write16(central, 0);
        write16(central, 0);
        write32(central, 0);
        write32(central, offset);
        central.append(name);
        ++count;
    }
    const quint32 cdOffset = quint32(out.size());
    out.append(central);
    write32(out, 0x06054b50);
    write16(out, 0);
    write16(out, 0);
    write16(out, count);
    write16(out, count);
    write32(out, quint32(central.size()));
    write32(out, cdOffset);
    write16(out, 0);
    return out;
}

}  // namespace ic
