#include "jobs/JobText.h"

#include <QRegularExpression>

namespace ic {
namespace {

QString fieldAfter(const QString &text, const QStringList &labels)
{
    for (const auto &label : labels) {
        const QRegularExpression re(QStringLiteral("(?:^|\\n)\\s*%1\\s*[:\\-]\\s*(.+)").arg(QRegularExpression::escape(label)),
                                    QRegularExpression::CaseInsensitiveOption);
        const auto match = re.match(text);
        if (match.hasMatch())
            return match.captured(1).trimmed();
    }
    return {};
}

}  // namespace

QString JobText::htmlToText(const QString &html)
{
    QString text = html;
    text.replace(QRegularExpression(QStringLiteral("(?is)<script[^>]*>.*?</script>")), QString());
    text.replace(QRegularExpression(QStringLiteral("(?is)<style[^>]*>.*?</style>")), QString());
    text.replace(QRegularExpression(QStringLiteral("(?i)<br\\s*/?>")), QStringLiteral("\n"));
    text.replace(QRegularExpression(QStringLiteral("(?i)</p>")), QStringLiteral("\n"));
    text.replace(QRegularExpression(QStringLiteral("(?i)</(div|li|h[1-6]|tr)>")), QStringLiteral("\n"));
    text.replace(QRegularExpression(QStringLiteral("<[^>]+>")), QStringLiteral(" "));
    text.replace(QStringLiteral("&nbsp;"), QStringLiteral(" "));
    text.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    text.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
    text.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    text.replace(QRegularExpression(QStringLiteral("[ \\t]+")), QStringLiteral(" "));
    text.replace(QRegularExpression(QStringLiteral("\\n{3,}")), QStringLiteral("\n\n"));
    return text.trimmed();
}

QVariantMap JobText::interpret(const QString &text, const QString &url)
{
    const QString plain = text.contains(QLatin1Char('<')) ? htmlToText(text) : text.trimmed();
    QVariantMap profile;
    profile.insert(QStringLiteral("sourceText"), plain.left(200000));
    profile.insert(QStringLiteral("url"), url);
    QString title = fieldAfter(plain, {QStringLiteral("Job title"), QStringLiteral("Position"), QStringLiteral("Role")});
    QString company = fieldAfter(plain, {QStringLiteral("Company"), QStringLiteral("Employer")});
    const QString location = fieldAfter(plain, {QStringLiteral("Location")});
    const QString seniority = fieldAfter(plain, {QStringLiteral("Seniority"), QStringLiteral("Level")});
    if (title.isEmpty()) {
        const auto first = plain.section(QLatin1Char('\n'), 0, 0).trimmed();
        if (first.size() > 3 && first.size() < 120)
            title = first;
    }
    profile.insert(QStringLiteral("title"), title);
    profile.insert(QStringLiteral("company"), company);
    profile.insert(QStringLiteral("location"), location);
    profile.insert(QStringLiteral("seniority"), seniority);
    profile.insert(QStringLiteral("untrusted"), true);
    return profile;
}

}  // namespace ic
