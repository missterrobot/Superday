#pragma once

#include "persistence/Database.h"

namespace ic {

struct DevelopmentCase {
    QString source;
    QString question;
    QString expected;
    QStringList variants;
    int scenario = 0;
    int turn = 0;
    QStringList requirements;
    qint64 questionId = 0;
    QString expectedSource = QStringLiteral("generated");

    bool operator==(const DevelopmentCase &) const = default;
    QString recordingPath(const QString &root) const;
    bool heard(const QString &text) const;
    bool resembles(const QString &text) const;
    bool correctSource(const QString &actual, qint64 matchedId) const;
    bool accepts(const QString &answer, const QString &heardQuestion = {}) const;
};

QVector<DevelopmentCase> developmentScript(const QVector<QuestionRecord> &rows);
int developmentMatch(const QVector<DevelopmentCase> &script, const QString &speech, int nextRow = -1);
QVector<DevelopmentCase> followUpCases();

} // namespace ic
