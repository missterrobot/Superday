#pragma once

#include <QHash>
#include <QRegularExpression>
#include <QStringList>

namespace ic {

// Built once per preparation. Only the short prompt goes to local Whisper.
class TranscriptVocabulary {
public:
    explicit TranscriptVocabulary(const QString &resume = {}, const QString &talkTrack = {},
                                  const QString &role = {}, const QString &terminology = {});
    QString prompt() const { return prompt_; }
    QString correctNames(const QString &text) const;
    QStringList correctSegments(const QStringList &segments) const;

private:
    QString resolve(const QRegularExpressionMatch &match) const;
    QString prompt_;
    QHash<QString, QStringList> namesByContext_;
};

}  // namespace ic
