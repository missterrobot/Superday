#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>

namespace ic {

class ZipArchive {
public:
    static QByteArray readFile(const QByteArray &zipBytes, const QString &name, QString *error);
    static QByteArray build(const QHash<QString, QByteArray> &files);
};

}  // namespace ic
