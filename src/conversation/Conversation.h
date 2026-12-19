#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace ic {

struct LiveQuestionDecision {
    enum class Action { Invalid, Wait, Context, Answer };

    Action action = Action::Invalid;
    QString spokenAnswer;

    static QString activeRequest(const QString &speech);
    static LiveQuestionDecision parse(const QString &json);
};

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
    void appendLiveSpeech(const QString &text);
    void finishLiveSpeech();
    const QString &pendingLiveSpeech() const { return pendingSpeech_; }
    const QString &earlierLiveSpeech() const { return earlierSpeech_; }
    QString resolveFollowUp(const QString &utterance) const;
    QString compactSummary() const;
    const ConversationSnapshot &snapshot() const { return snapshot_; }
    void reset();

private:
    ConversationSnapshot snapshot_;
    QStringList window_;
    QString pendingSpeech_;
    QString earlierSpeech_;
};

// Decoder revisions replace the open segment. Only endpointed fragments are carried forward.
class QuestionTurn {
public:
    QString preview(const QString &segment) const;
    QString finish(const QString &segment, bool exactBankMatch);
    void reset() { lead_.clear(); }
private:
    QString lead_;
};

class QuestionRecognizer {
public:
    static bool likelyQuestion(const QString &utterance);
    static bool completeAtPause(const QString &utterance);
    static QString exampleQuestion(const QString &utterance);
    static QStringList recoveryQuestions(const QStringList &segments, const QStringList &answered = {});
    static bool usesCandidateProfile(const QString &utterance);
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
    static bool numbersGrounded(const QString &answer, const QString &corpus);
    static QString applyHeardNumbers(const QString &answer, const QString &canonicalQuestion, const QString &heard);
    static QString asGuide(const QString &text);
    static bool figuresChanged(const QString &canonicalQuestion, const QString &heard);
    static bool honorsHeardFigures(const QString &answer, const QString &canonicalQuestion, const QString &heard);
    static bool keepsGuideShape(const QString &guide, const QString &spoken);
    static QString figureChangeNote(const QString &canonicalQuestion, const QString &heard);
};

}  // namespace ic
