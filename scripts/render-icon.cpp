// From the repository root with Qt 6 and pkg-config on PATH:
// c++ -std=c++20 scripts/render-icon.cpp -o builds/render-icon $(pkg-config --cflags --libs Qt6Gui)
// builds/render-icon
#include <QBuffer>
#include <QDataStream>
#include <QDir>
#include <QPainter>
#include <QPainterPath>
#include <QVector>

// The six posts sit on a 64-unit grid. Two gaps separate the woven diagonals.
static QImage icon(int size)
{
    QImage image(size * 4, size * 4, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(image.width() / 64., image.width() / 64.);
    QLinearGradient gold(14, 1, 48, 63);
    gold.setColorAt(0, QColor("#ffdc9b"));
    gold.setColorAt(1, QColor("#ee9959"));
    p.setPen(Qt::NoPen);
    p.setBrush(gold);
    p.drawRoundedRect(QRectF(1, 1, 62, 62), 15, 15);

    QPainterPath ribbon;
    ribbon.moveTo(32, 19);
    ribbon.lineTo(32, 28);
    ribbon.lineTo(45, 37);
    ribbon.lineTo(45, 45);
    ribbon.quadTo(45, 46.5, 43.7, 47.4);
    ribbon.lineTo(33.8, 54.3);
    ribbon.quadTo(32, 55.5, 30.2, 54.3);
    ribbon.lineTo(20.3, 47.4);
    ribbon.quadTo(19, 46.5, 19, 45);
    ribbon.lineTo(19, 37);
    ribbon.lineTo(20.7, 35.8);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor("#241b1a"), size < 24 ? 4.5 : 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(ribbon);
    p.translate(64, 64);
    p.rotate(180);
    p.drawPath(ribbon);
    p.end();
    return image.scaled(size, size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

int main()
{
    if (!QDir().mkpath("assets") || !icon(512).save("assets/superday.png"))
        return 1;
    const QVector<int> sizes{16, 20, 24, 32, 40, 48, 64, 128, 256};
    QFile file("assets/superday.ico");
    if (!file.open(QIODevice::WriteOnly))
        return 1;
    QDataStream out(&file);
    out.setByteOrder(QDataStream::LittleEndian);
    out << quint16(0) << quint16(1) << quint16(sizes.size());
    QByteArray data;
    for (int size : sizes) {
        QBuffer png;
        png.open(QIODevice::WriteOnly);
        if (!icon(size).save(&png, "PNG"))
            return 1;
        out << quint8(size) << quint8(size) << quint16(0) << quint16(1) << quint16(32)
            << quint32(png.size()) << quint32(6 + 16 * sizes.size() + data.size());
        data.append(png.data());
    }
    return file.write(data) == data.size() && out.status() == QDataStream::Ok ? 0 : 1;
}
