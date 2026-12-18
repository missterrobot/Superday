#pragma once

#include <QStringList>
#include <QUrl>
#include <functional>

class QObject;

namespace ic {

struct FilePickerOptions {
    QString title;
    QString directory;
    QString fileType;
    QStringList patterns;
    bool multiple = false;
    bool save = false;
    bool selectFolder = false;
};

// An empty selection with no error means the user cancelled.
using FilePickerResult = std::function<void(const QList<QUrl> &, const QString &)>;
void pickLocalFiles(QObject *owner, const FilePickerOptions &options, FilePickerResult done);

} // namespace ic
