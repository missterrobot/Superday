#include "platform/common/FilePicker.h"

#include <QDir>
#include <QProcess>
#include <QStandardPaths>

namespace ic {

void pickLocalFiles(QObject *owner, const FilePickerOptions &options, FilePickerResult done)
{
    const auto kde = QStandardPaths::findExecutable(QStringLiteral("kdialog"));
    const auto gtk = QStandardPaths::findExecutable(QStringLiteral("zenity"));
    const bool useKde = !kde.isEmpty() && (gtk.isEmpty()
        || qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains(QStringLiteral("KDE"), Qt::CaseInsensitive));
    if (!useKde && gtk.isEmpty()) {
        done({}, QStringLiteral("The system file picker requires KDialog or Zenity."));
        return;
    }

    const QString patterns = options.patterns.join(QLatin1Char(' '));
    QStringList args{QStringLiteral("--title"), options.title};
    if (options.selectFolder) {
        if (useKde)
            args << QStringLiteral("--getexistingdirectory") << options.directory;
        else
            args << QStringLiteral("--file-selection") << QStringLiteral("--directory")
                 << QStringLiteral("--filename=") + QDir(options.directory).absolutePath() + QLatin1Char('/');
    } else if (useKde) {
        if (options.multiple)
            args << QStringLiteral("--multiple") << QStringLiteral("--separate-output");
        args << (options.save ? QStringLiteral("--getsavefilename") : QStringLiteral("--getopenfilename")) << options.directory
             << QStringLiteral("%1 (%2);;All files (*)").arg(options.fileType, patterns);
    } else {
        if (options.save) args << QStringLiteral("--save") << QStringLiteral("--confirm-overwrite");
        args << QStringLiteral("--file-selection")
             << QStringLiteral("--filename=") + QDir(options.directory).absolutePath() + QLatin1Char('/')
             << QStringLiteral("--file-filter=%1 | %2").arg(options.fileType, patterns)
             << QStringLiteral("--file-filter=All files | *");
        if (options.multiple)
            args << QStringLiteral("--multiple") << QStringLiteral("--separator=\n");
    }

    auto *process = new QProcess(owner);
    QObject::connect(process, &QProcess::errorOccurred, owner, [process, done](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            process->deleteLater();
            done({}, QStringLiteral("Could not start the system file picker. %1").arg(process->errorString()));
        }
    });
    QObject::connect(process, &QProcess::finished, owner, [process, done](int code, QProcess::ExitStatus status) {
        process->deleteLater();
        if (status != QProcess::NormalExit || (code != 0 && code != 1)) {
            done({}, QStringLiteral("The system file picker closed unexpectedly."));
            return;
        }
        QList<QUrl> files;
        if (code == 0) {
            const auto output = QString::fromUtf8(process->readAllStandardOutput());
            for (const auto &path : output.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
                files.append(QUrl::fromLocalFile(path));
        }
        done(files, {});
    });
    process->start(useKde ? kde : gtk, args);
}

} // namespace ic
