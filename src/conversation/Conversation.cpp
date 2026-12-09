#include "conversation/Conversation.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace ic {
namespace {

const QStringList kQuestionCues = {
    QStringLiteral("what"), QStringLiteral("why"), QStringLiteral("how"), QStringLiteral("when"),
    QStringLiteral("where"), QStringLiteral("who"), QStringLiteral("which"), QStringLiteral("tell me"),
    QStringLiteral("walk me"), QStringLiteral("describe"), QStringLiteral("explain"),
    QStringLiteral("can you"), QStringLiteral("could you"), QStringLiteral("would you"),
    QStringLiteral("elaborate"), QStringLiteral("give me an example"), QStringLiteral("talk about"),
};

bool containsUnsupportedNumber(const QString &answer, const QString &corpus)
{
    static const QRegularExpression number(QStringLiteral("\\$?\\d+(?:[.,]\\d+)?%?"));
    auto it = number.globalMatch(answer);
    while (it.hasNext()) {
        const QString token = it.next().captured(0);
        if (!corpus.contains(token))
            return true;
    }
    return false;
}

}  // namespace

void ConversationState::noteQuestion(qint64 questionId, const QString &question, const QStringList &concepts)
{
    snapshot_.previousQuestion = question;
    snapshot_.currentQuestionId = questionId;
    snapshot_.subject = question.left(180);
    snapshot_.recentConcepts = concepts.mid(0, 8);
    snapshot_.ambiguousReference = false;
    window_.push_back(QStringLiteral("Q: ") + question);
    while (window_.size() > 8)
        window_.removeFirst();
}

void ConversationState::noteCandidateUtterance(const QString &text)
{
    snapshot_.recentResponse = text.left(600);
    window_.push_back(QStringLiteral("A: ") + text.left(240));
    while (window_.size() > 8)
        window_.removeFirst();
}

QString ConversationState::resolveFollowUp(const QString &utterance) const
{
    const QString lower = utterance.toLower();
    const bool refers = lower.contains(QStringLiteral("that")) || lower.contains(QStringLiteral("previous"))
                        || lower.contains(QStringLiteral("elaborate")) || lower.contains(QStringLiteral("why was"))
                        || lower.contains(QStringLiteral("what happened")) || lower.contains(QStringLiteral("downside"));
    if (!refers)
        return utterance;
    if (snapshot_.previousQuestion.isEmpty() && snapshot_.referencedExperience.isEmpty())
        return utterance;
    return utterance + QStringLiteral(" [context: ") + snapshot_.previousQuestion + QStringLiteral("]");
}

QString ConversationState::compactSummary() const
{
    return window_.join(QStringLiteral("\n")).left(1600);
}

void ConversationState::reset()
{
    snapshot_ = {};
    window_.clear();
}

bool QuestionRecognizer::likelyQuestion(const QString &utterance)
{
    const QString text = utterance.trimmed().toLower();
    if (text.size() < 8)
        return false;
    if (text.endsWith(QLatin1Char('?')))
        return true;
    for (const auto &cue : kQuestionCues) {
        if (text.startsWith(cue) || text.contains(QLatin1Char(' ') + cue))
            return true;
    }
    return false;
}

QString RefinementValidator::partialSpoken(const QString &json)
{
    const QString key = QStringLiteral("\"spokenAnswer\"");
    const int at = json.indexOf(key);
    if (at < 0)
        return {};
    int i = json.indexOf(QLatin1Char(':'), at + key.size());
    if (i < 0)
        return {};
    ++i;
    while (i < json.size() && json.at(i).isSpace())
        ++i;
    if (i >= json.size() || json.at(i) != QLatin1Char('"'))
        return {};
    ++i;
    QString out;
    while (i < json.size()) {
        const QChar c = json.at(i);
        if (c == QLatin1Char('\\')) {
            if (i + 1 >= json.size())
                break;
            const QChar next = json.at(i + 1);
            if (next == QLatin1Char('n'))
                out += QLatin1Char('\n');
            else if (next == QLatin1Char('t'))
                out += QLatin1Char('\t');
            else
                out += next;
            i += 2;
            continue;
        }
        if (c == QLatin1Char('"'))
            break;
        out += c;
        ++i;
    }
    return out.trimmed();
}

RefinementDraft RefinementValidator::parse(const QString &json, const QString &expectedQuestionId,
                                           const QStringList &allowedFactIds, const QString &sourceCorpus)
{
    RefinementDraft draft;
    QJsonParseError error;
    const auto doc = QJsonDocument::fromJson(json.toUtf8(), &error);
    if (!doc.isObject()) {
        draft.error = error.error == QJsonParseError::NoError ? QStringLiteral("Refinement was not a JSON object.")
                                                              : error.errorString();
        return draft;
    }
    const auto obj = doc.object();
    draft.questionId = obj.value(QStringLiteral("questionId")).toString();
    if (!expectedQuestionId.isEmpty() && draft.questionId != expectedQuestionId) {
        draft.error = QStringLiteral("Refinement belongs to an older question.");
        return draft;
    }
    draft.interpretedQuestion = obj.value(QStringLiteral("interpretedQuestion")).toString();
    draft.preparedAnswerId = obj.value(QStringLiteral("preparedAnswerId")).toVariant().toLongLong();
    draft.spokenAnswer = obj.value(QStringLiteral("spokenAnswer")).toString().trimmed();
    draft.confidence = obj.value(QStringLiteral("confidence")).toDouble();
    for (const auto &point : obj.value(QStringLiteral("talkingPoints")).toArray())
        draft.talkingPoints.push_back(point.toString());
    for (const auto &fact : obj.value(QStringLiteral("factIds")).toArray()) {
        const auto id = fact.toVariant().toLongLong();
        if (!allowedFactIds.contains(QString::number(id))) {
            draft.error = QStringLiteral("Refinement cited a candidate fact that was not provided.");
            return draft;
        }
        draft.factIds.push_back(id);
    }
    for (const auto &item : obj.value(QStringLiteral("uncertainties")).toArray())
        draft.uncertainties.push_back(item.toString());
    if (draft.spokenAnswer.isEmpty()) {
        draft.error = QStringLiteral("Refinement did not include a spoken answer.");
        return draft;
    }
    if (containsUnsupportedNumber(draft.spokenAnswer, sourceCorpus)) {
        draft.uncertainties.push_back(QStringLiteral("A figure in the refinement is not in the supplied facts."));
        draft.error = QStringLiteral("Refinement introduced a number that is not in the candidate facts.");
        return draft;
    }
    draft.valid = true;
    return draft;
}

}  // namespace ic
