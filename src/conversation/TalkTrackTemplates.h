#pragma once

#include <QStringList>
#include <QVector>

namespace ic {

struct TalkTrackTemplate {
    QString category;
    QString topic;
    QString question;
    QString hint;
    QStringList variants;
};

const QVector<TalkTrackTemplate> &firstRoundQuestions();
const TalkTrackTemplate *talkTrackTemplate(const QString &category);
bool incompleteTalkTrack(const QString &category, const QString &spoken);

} // namespace ic
