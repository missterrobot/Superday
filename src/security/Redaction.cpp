#include "security/Redaction.h"

#include <QRegularExpression>

namespace ic {

QString Redaction::scrub(const QString &text)
{
    QString out = text;
    out.replace(QRegularExpression(QStringLiteral("sk-[A-Za-z0-9_\\-]{10,}")), QStringLiteral("[redacted-key]"));
    out.replace(QRegularExpression(QStringLiteral("Bearer\\s+[A-Za-z0-9_\\-\\.]{8,}")), QStringLiteral("Bearer [redacted]"));
    return out;
}

QString Redaction::promptCorpus(const QString &text)
{
    QString out = scrub(text);
    out.replace(QRegularExpression(QStringLiteral("(?i)(email|phone|address)\\s*[:\\-]\\s*\\S+")),
                QStringLiteral("\\1: [omitted]"));
    return out;
}

}  // namespace ic
