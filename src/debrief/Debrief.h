#pragma once
#include <QJsonObject>
#include <QSet>
#include <QVariantMap>

namespace ic
{
// One immutable, numbered set of sources per review. No live answers, account details or resume fields.
struct DebriefInput
{
    QVariantList lines;
    // Local labels only. Keep them out of model inputs and existing review digests.
    QHash<qint64, QString> speakers;
    bool complete = false;
    qint64 expires = 0;
    QString revision;
    void add(QVariantMap source, const QString &text);
    static bool interviewAudio(const QVariant &source) { return source == "Zoom" || source == "PC output"; }
    void finalize(bool allSessionsCovered);
    QString preview() const;
    QList<QList<int>> sections() const;
    QString prompt(const QList<int> &section) const;
    static QString instructions(bool coaching);
    static QJsonObject schema();
    // Validate a section against its own IDs before combining it with the other sections.
    QVariantList parse(const QList<int> &section, const QString &response, bool *ok) const;
    QVariantMap merge(const QList<QVariantList> &parts) const;
};
} // namespace ic
