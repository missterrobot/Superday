#include "calendar/EventLinks.h"

#include <QRegularExpression>
#include <QUrlQuery>

namespace ic::EventLinks
{
namespace
{
QUrl secureLink(const QString &link)
{
    if (link.size() > 4096 || link.contains('\\'))
        return {};
    const QUrl url(link.trimmed(), QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != "https" || url.host().isEmpty() || url.port(443) != 443
        || url.authority().contains('@') || url.path().split('/').contains(".."))
        return {};
    return url;
}
}

QUrl calendar(const QString &link)
{
    const auto url = secureLink(link);
    if (url.host() != "calendar.google.com" && url.host() != "www.google.com")
        return {};
    static const QRegularExpression path(R"(^/calendar(?:/u/\d+)?/(?:r/)?(?:event(?:edit)?|eventview)(?:/[\w=-]+)?/?$)");
    return path.match(url.path()).hasMatch() ? url : QUrl{};
}

QUrl message(const QString &link)
{
    const auto url = secureLink(link);
    static const QRegularExpression path(R"(^/mail(?:/u/[^/]+)?/?$)");
    if (url.host() != "mail.google.com" || !path.match(url.path()).hasMatch())
        return {};
    // A mailbox, compose window or search alone is not a message. Keep conversation
    // links from labels and searches as well as Gmail's older thread URLs.
    static const QRegularExpression thread(R"(^(?:(?:inbox|all|starred|sent|important|spam|trash|snoozed|drafts)|(?:search|label|category)/.+)/[A-Za-z0-9_-]{8,}$)");
    static const QRegularExpression id(R"(^[a-zA-Z0-9_-]{8,}$)");
    static const QRegularExpression permalink(R"(^(?:msg-[af]:)?[a-zA-Z0-9_-]{8,}$)");
    const QUrlQuery query(url);
    if (query.hasQueryItem("compose") || query.queryItemValue("view") == "cm")
        return {};
    if (thread.match(url.fragment()).hasMatch() || id.match(query.queryItemValue("th")).hasMatch()
        || permalink.match(query.queryItemValue("permmsgid", QUrl::FullyDecoded)).hasMatch())
        return url;
    return {};
}

QUrl search(const QString &title, const QString &account)
{
    auto phrase = title.simplified().left(260);
    phrase.replace('"', ' ').replace('\\', ' ');
    phrase = phrase.simplified();
    if (phrase.isEmpty() || account.isEmpty())
        return {};
    return QUrl::fromEncoded("https://mail.google.com/mail/?authuser=" + QUrl::toPercentEncoding(account)
                             + "#search/" + QUrl::toPercentEncoding("subject:\"" + phrase + "\""));
}

QVariantMap describe(const QJsonObject &event, const QString &account)
{
    const auto organizer = event["organizer"].toObject();
    const auto address = organizer["email"].toString().simplified().left(254);
    const auto source = secureLink(event["source"].toObject()["url"].toString());
    const auto email = message(source.toString(QUrl::FullyEncoded));
    QString origin;
    if (event["eventType"] == "fromGmail" || !email.isEmpty())
        origin = "From Gmail";
    else if (!source.isEmpty() && source.host() != "mail.google.com")
        origin = "Source · " + QString::fromLatin1(QUrl::toAce(source.host()));
    else if (organizer["self"].toBool() || (!address.isEmpty() && address.compare(account, Qt::CaseInsensitive) == 0))
        origin = "Organized by you";
    else if (!address.isEmpty())
        origin = "Organizer · " + address;
    return {{"calendar", calendar(event["htmlLink"].toString())}, {"message", email},
            {"origin", origin}, {"title", event["summary"].toString().simplified().left(260)}};
}
} // namespace ic::EventLinks
