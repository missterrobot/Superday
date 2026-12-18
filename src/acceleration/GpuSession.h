#pragma once

#include <QProcess>
#include <QThread>
#include <QVector>

namespace ic {

// Created when a model is loaded. A dedicated event loop owns the pipe across
// calls from the UI and the different QtConcurrent decoding threads.
class GpuSession {
public:
    static QString executable();
    GpuSession();
    ~GpuSession();
    bool start(const QString &model, QString &description);
    bool decode(const QVector<float> &samples, const QByteArray &prompt, QStringList &segments);

private:
    QByteArray exchange(const QByteArray &payload, int timeoutMs);
    QThread thread_;
    QProcess *process_ = new QProcess;
};

} // namespace ic
