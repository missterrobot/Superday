#pragma once

#include <QString>
#include <QUrl>

namespace ic {

struct UrlCheck {
    bool allowed = false;
    QString reason;
    QUrl url;
};

class UrlGuard {
public:
    static UrlCheck inspect(const QUrl &url);
    static bool isPrivateAddress(const QString &address);
};

}  // namespace ic
