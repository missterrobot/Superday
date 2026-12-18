#include "acceleration/GpuSession.h"
#include "acceleration/Protocol.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QJsonArray>
#include <QJsonDocument>

namespace ic {

QString GpuSession::executable()
{
    // Never search PATH, the working directory or the model directory.
    QString path = QCoreApplication::applicationDirPath() + QStringLiteral("/superday-accelerator");
#ifdef Q_OS_WIN
    path += QStringLiteral(".exe");
#endif
    return path;
}

GpuSession::GpuSession()
{
    process_->moveToThread(&thread_);
    QObject::connect(&thread_, &QThread::finished, process_, &QObject::deleteLater);
    thread_.start();
}

GpuSession::~GpuSession()
{
    QMetaObject::invokeMethod(process_, [this] {
        if (process_->state() != QProcess::NotRunning) {
            process_->closeWriteChannel();
            if (!process_->waitForFinished(500)) {
                process_->kill();
                process_->waitForFinished(1000);
            }
        }
    }, Qt::BlockingQueuedConnection);
    thread_.quit();
    thread_.wait();
}

QByteArray GpuSession::exchange(const QByteArray &payload, int timeoutMs)
{
    if (payload.isEmpty() || payload.size() > acceleration::maxPacket)
        return {};
    QByteArray reply;
    QMetaObject::invokeMethod(process_, [&] {
        if (process_->state() != QProcess::Running)
            return;
        QDeadlineTimer deadline(timeoutMs);
        const auto bytes = acceleration::frame(payload);
        if (process_->write(bytes) != bytes.size())
            return;
        auto read = [&](qint64 size) -> QByteArray {
            while (process_->bytesAvailable() < size) {
                if (deadline.hasExpired() || !process_->waitForReadyRead(int(deadline.remainingTime())))
                    return {};
            }
            return process_->read(size);
        };
        const auto size = acceleration::packetSize(read(8));
        if (size)
            reply = read(size);
    }, Qt::BlockingQueuedConnection);
    return reply;
}

bool GpuSession::start(const QString &model, QString &description)
{
    QMetaObject::invokeMethod(process_, [this] {
        process_->setStandardErrorFile(QProcess::nullDevice());
        process_->setWorkingDirectory(QCoreApplication::applicationDirPath());
        process_->start(executable(), QStringList{});
        process_->waitForStarted(3000);
    }, Qt::BlockingQueuedConnection);
    const auto reply = exchange(model.toUtf8(), 15000);
    if (!reply.startsWith("ready:")) {
        description = reply == "unavailable" ? QStringLiteral("CPU (no compatible discrete GPU)")
                                             : QStringLiteral("CPU (GPU initialization failed)");
        return false;
    }
    description = QString::fromUtf8(reply.mid(6));
    return true;
}

bool GpuSession::decode(const QVector<float> &samples, const QByteArray &prompt, QStringList &segments)
{
    if (samples.size() > acceleration::maxSamples)
        return false;
    QByteArray packet;
    QDataStream stream(&packet, QIODevice::WriteOnly);
    stream << quint32(samples.size());
    packet.append(reinterpret_cast<const char *>(samples.constData()), samples.size() * sizeof(float));
    packet += prompt;
    const auto response = QJsonDocument::fromJson(exchange(packet, 15000));
    if (!response.isArray())
        return false;
    const auto texts = response.array();
    for (const auto &item : texts) {
        if (!item.isString())
            return false;
        segments.append(item.toString());
    }
    return true;
}

} // namespace ic
