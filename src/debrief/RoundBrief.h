#pragma once
#include <QJsonObject>
#include <QVariantMap>

namespace ic
{
struct QuestionRecord;
// A temporary view of one application cycle. Rebuild from the encrypted sources
// instead of keeping a second copy after a transcript is edited or expires.
struct RoundBrief
{
    QVariantMap page;
    QVariantList sources;
    QByteArray revision;
    qint64 expires = 0;
    QString prompt() const;
    static QString instructions();
    static QJsonObject schema();
    QVariantList questions(const QString &response) const;
    static QVariantMap coverage(const QVariantList &questions, const QVector<QuestionRecord> &saved);
};
} // namespace ic
