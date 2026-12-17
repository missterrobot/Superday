#include "calendar/ThankYou.h"
#include <QDateTime>
#include <QLocale>
#include <QRegularExpression>
#include <QUuid>

namespace ic::ThankYou
{
namespace
{
bool mailbox(const QString &value)
{
    // One plain mailbox. Deliberately exclude lists, names, comments and header folding.
    static const QRegularExpression address(
        R"(\A[A-Za-z0-9_+%'-]+(?:\.[A-Za-z0-9_+%'-]+)*@(?:[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?\.)+[A-Za-z]{2,63}\z)");
    return value.size() <= 254 && value.indexOf('@') <= 64 && address.match(value).hasMatch();
}

QByteArray encodedSubject(const QString &subject)
{
    // Each RFC 2047 encoded word fits on a line and ends at a UTF-8 boundary.
    QByteArrayList words;
    const auto utf8 = subject.toUtf8();
    for (qsizetype i = 0; i < utf8.size();) {
        auto end = qMin(i + 42, utf8.size());
        while (end < utf8.size() && (utf8[end] & 0xc0) == 0x80)
            --end;
        words << "=?UTF-8?B?" + utf8.mid(i, end - i).toBase64() + "?=";
        i = end;
    }
    return words.join("\r\n ");
}
} // namespace

QString body(const QVariantMap &task, const QString &candidate, const QString &topic)
{
    auto first = task["name"].toString().simplified().section(' ', 0, 0);
    const auto company = task["company"].toString().simplified();
    const auto role = task["title"].toString().simplified();
    const auto about = (role.isEmpty() ? QString("the opportunity") : "the " + role + " role") +
                       (company.isEmpty() ? QString() : " at " + company);
    const auto detail = topic.simplified();
    const QString closing = detail.isEmpty()
        ? "I enjoyed our conversation and would welcome the chance to work with the team."
        : "I especially enjoyed our discussion about " + detail + ".";
    return QString("%1,\n\nThank you for taking the time to speak with me about %2. %3\n\nBest,\n%4")
        .arg(first.isEmpty() ? QString("Hello") : "Hi " + first, about, closing, candidate.simplified());
}

QVariantList topics(const QString &takeaway, const QVariantList &lines)
{
    // Only propose locally grounded phrases. A suggestion stays outside the email
    // until the user chooses it. Never insert a whole transcript or a private note.
    static const QRegularExpression cue(
        R"((?:\b(?:discussed|talked about|spoke about|learned about|covered|explained|hearing about|asked about|focus on|focused on)\s+|\b(?:topic|highlight|discussion)\s*:\s*)([^.!?;\n]{4,115})(?=[.!?;\n]|$))",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression exclude(R"([@<>]|https?://|\b(?:confidential|private|password|salary|compensation|secret)\b)",
                                             QRegularExpression::CaseInsensitiveOption);
    QVariantList result;
    QStringList seen;
    auto add = [&](const QString &text, const QString &label) {
        auto matches = cue.globalMatch(text);
        while (result.size() < 3 && matches.hasNext()) {
            auto value = matches.next().captured(1).simplified();
            if (value.size() < 4 || exclude.match(value).hasMatch() || seen.contains(value, Qt::CaseInsensitive))
                continue;
            seen.append(value);
            result.append(QVariantMap{{"topic", value}, {"source", label}});
        }
    };
    add(takeaway, "Saved takeaway");
    for (const auto &source : {"Notes", "Zoom", "You"}) {
        for (const auto &line : lines) {
            if (result.size() == 3)
                return result;
            const auto row = line.toMap();
            if (row["source"] == source)
                add(row["text"].toString(), row["label"].toString());
        }
    }
    return result;
}

QString validate(const QVariantMap &mail)
{
    if (!mailbox(mail["from"].toString()))
        return "Reconnect the Google account and check the sender.";
    if (!mailbox(mail["to"].toString()))
        return "Enter one email address, without a name or additional recipients.";
    const auto subject = mail["subject"].toString(), text = mail["body"].toString();
    static const QRegularExpression control("[\\p{Cc}\\p{Cf}\\p{Zl}\\p{Zp}]");
    if (subject.trimmed().isEmpty() || subject.size() > 240 || control.match(subject).hasMatch())
        return "Use a one-line subject of up to 240 characters.";
    if (text.trimmed().isEmpty() || text.size() > 16000 || text.contains(QChar::Null))
        return "Enter a message of up to 16,000 characters.";
    return {};
}

QJsonObject message(const QVariantMap &mail)
{
    if (!validate(mail).isEmpty())
        return {};
    const auto date = QLocale::c().toString(QDateTime::currentDateTimeUtc(), "ddd, dd MMM yyyy HH:mm:ss").toLatin1();
    const auto uid = QUuid::createUuid().toString(QUuid::Id128).toLatin1();
    QByteArray raw = "Date: " + date + " +0000\r\nMessage-ID: <" + uid + "@superday.local>\r\n"
                     "From: " + mail["from"].toString().toLatin1() + "\r\nTo: " + mail["to"].toString().toLatin1() +
                     "\r\nSubject: " + encodedSubject(mail["subject"].toString()) +
                     "\r\nMIME-Version: 1.0\r\nContent-Type: text/plain; charset=UTF-8\r\n"
                     "Content-Transfer-Encoding: base64\r\n\r\n";
    auto body = mail["body"].toString().toUtf8();
    body.replace("\r\n", "\n").replace('\r', '\n').replace("\n", "\r\n");
    const auto data = body.toBase64();
    for (qsizetype i = 0; i < data.size(); i += 76)
        raw += data.mid(i, 76) + "\r\n";
    return {{"raw", QString::fromLatin1(raw.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals))}};
}
} // namespace ic::ThankYou
