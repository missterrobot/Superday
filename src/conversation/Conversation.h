#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace ic {

struct ConversationSnapshot {
    QString subject;
    QString previousQuestion;
    QString recentResponse;
    QString referencedExperience;
    qint64 currentQuestionId = 0;
    QStringList recentConcepts;
    bool ambiguousReference = false;
};

class ConversationState {
public:
    void noteQuestion(qint64 questionId, const QString &question, const QStringList &concepts);
    void noteCandidateUtterance(const QString &text);
    QString resolveFollowUp(const QString &utterance) const;
    QString compactSummary() const;
    const ConversationSnapshot &snapshot() const { return snapshot_; }
    void reset();

private:
    ConversationSnapshot snapshot_;
    QStringList window_;
};

class QuestionRecognizer {
public:
    static bool likelyQuestion(const QString &utterance);
};

struct RefinementDraft {
    QString questionId;
    QString interpretedQuestion;
    qint64 preparedAnswerId = 0;
    QString spokenAnswer;
    QStringList talkingPoints;
    QVector<qint64> factIds;
    double confidence = 0;
    QStringList uncertainties;
    bool valid = false;
    QString error;
};

class RefinementValidator {
public:
    static RefinementDraft parse(const QString &json, const QString &expectedQuestionId,
                                 const QStringList &allowedFactIds, const QString &sourceCorpus);
    static QString partialSpoken(const QString &json);
};

}  // namespace ic
