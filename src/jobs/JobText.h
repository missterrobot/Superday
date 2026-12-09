#pragma once

#include <QString>
#include <QVariantMap>

namespace ic {

class JobText {
public:
    static QString htmlToText(const QString &html);
    static QVariantMap interpret(const QString &text, const QString &url = {});
};

}  // namespace ic
