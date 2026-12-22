#include "conversation/Conversation.h"
#include "retrieval/Retriever.h"

#include <cmath>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

namespace ic {
namespace {

constexpr qsizetype kLiveSpeechLimit = 12000;

const QRegularExpression spokenAmount(
    QStringLiteral(R"([\d$€£%]|\b(?:minus|negative|zero|one|two|three|four|five|six|seven|eight|nine|ten|eleven|twelve|thirteen|fourteen|fifteen|sixteen|seventeen|eighteen|nineteen|twenty|thirty|forty|fifty|sixty|seventy|eighty|ninety|hundred|thousand|million|billion|half|double|twice)\b)"),
    QRegularExpression::CaseInsensitiveOption);

const QRegularExpression trailingFragment(
    QStringLiteral(R"(\b(?:and what|and what factors|and how|and why|what factors)[.?!,]*$)"),
    QRegularExpression::CaseInsensitiveOption);

const QStringList kQuestionCues = {
    QStringLiteral("what"), QStringLiteral("why"), QStringLiteral("how"), QStringLiteral("when"),
    QStringLiteral("where"), QStringLiteral("who"), QStringLiteral("which"), QStringLiteral("tell me"),
    QStringLiteral("walk me"), QStringLiteral("describe"), QStringLiteral("explain"),
    QStringLiteral("can you"), QStringLiteral("could you"), QStringLiteral("would you"),
    QStringLiteral("elaborate"), QStringLiteral("give me an example"), QStringLiteral("talk about"),
    QStringLiteral("compute"), QStringLiteral("calculate"), QStringLiteral("compare"),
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

const QRegularExpression &figureToken()
{
    static const QRegularExpression number(QStringLiteral("\\$?\\d+(?:,\\d{3})*(?:\\.\\d+)?(?:x|%)?"),
                                           QRegularExpression::CaseInsensitiveOption);
    return number;
}

QString questionBody(const QString &heard)
{
    const int context = heard.indexOf(QStringLiteral(" [context:"));
    return context < 0 ? heard : heard.left(context);
}

QStringList figureTokens(const QString &text)
{
    QStringList found;
    auto it = figureToken().globalMatch(questionBody(text));
    while (it.hasNext())
        found.push_back(it.next().captured(0));
    return found;
}

struct FigureChange {
    QString from;
    QString to;
};

void figureDiff(const QString &canonical, const QString &heard, QStringList *removed, QStringList *added)
{
    const QStringList from = figureTokens(canonical);
    const QStringList to = figureTokens(heard);
    QVector<bool> used(to.size(), false);
    for (const auto &token : from) {
        bool found = false;
        for (int i = 0; i < to.size(); ++i) {
            if (!used.at(i) && to.at(i).compare(token, Qt::CaseInsensitive) == 0) {
                used[i] = true;
                found = true;
                break;
            }
        }
        if (!found)
            removed->push_back(token);
    }
    for (int i = 0; i < to.size(); ++i) {
        if (!used.at(i))
            added->push_back(to.at(i));
    }
}

QVector<FigureChange> figureChanges(const QString &canonical, const QString &heard)
{
    // The same rate can change roles (20/30 becomes 30/40). Map the
    // alternatives together, even if the interviewer lists the higher one first.
    const auto rates = [](const QString &question) {
        static const QRegularExpression rate(QStringLiteral(R"((\d+(?:\.\d+)?)%\s+IRR\b)"),
                                              QRegularExpression::CaseInsensitiveOption);
        QStringList pair;
        auto it = rate.globalMatch(questionBody(question));
        while (it.hasNext())
            pair << it.next().captured(1);
        if (pair.size() != 2 || figureTokens(question).size() != 2 || pair[0].toDouble() == pair[1].toDouble())
            return QStringList{};
        if (pair[0].toDouble() > pair[1].toDouble())
            pair.swapItemsAt(0, 1);
        return pair;
    };
    const auto from = rates(canonical);
    if (!from.isEmpty()) {
        const auto to = rates(heard);
        if (!to.isEmpty()) {
            QVector<FigureChange> changes;
            for (int i = 0; i < 2; ++i)
                if (from[i] != to[i])
                    changes.append(FigureChange{from[i] + '%', to[i] + '%'});
            return changes;
        }
    }
    QStringList removed;
    QStringList added;
    figureDiff(canonical, heard, &removed, &added);
    QVector<FigureChange> changes;
    if (removed.size() != added.size())
        return changes;
    for (int i = 0; i < removed.size(); ++i) {
        if (removed.at(i).compare(added.at(i), Qt::CaseInsensitive) != 0)
            changes.push_back({removed.at(i), added.at(i)});
    }
    return changes;
}

bool containsFigure(const QString &text, const QString &token)
{
    const QRegularExpression needle(QStringLiteral("(?<![\\d.])") + QRegularExpression::escape(token) + QStringLiteral("(?!\\d)"),
                                    QRegularExpression::CaseInsensitiveOption);
    return needle.match(text).hasMatch();
}

bool parsePercent(const QString &token, double *value)
{
    static const QRegularExpression percent(QStringLiteral("^(\\d+(?:\\.\\d+)?)%$"));
    const auto match = percent.match(token);
    if (!match.hasMatch())
        return false;
    *value = match.captured(1).toDouble();
    return true;
}

QString refreshCompoundGrowth(QString text, const QVector<FigureChange> &changes)
{
    static const QRegularExpression compound(
        QStringLiteral("(\\d+(?:\\.\\d+)?)%(\\s+over\\s+)(\\d+)(\\s+years?)"),
        QRegularExpression::CaseInsensitiveOption);
    for (const auto &change : changes) {
        double oldPercent = 0;
        double newPercent = 0;
        if (!parsePercent(change.from, &oldPercent) || !parsePercent(change.to, &newPercent))
            continue;
        QString rebuilt;
        int last = 0;
        auto it = compound.globalMatch(text);
        while (it.hasNext()) {
            const auto match = it.next();
            const int years = match.captured(3).toInt();
            const double shown = match.captured(1).toDouble();
            if (years < 2 || years > 15) {
                continue;
            }
            const double oldTotal = (std::pow(1.0 + oldPercent / 100.0, years) - 1.0) * 100.0;
            if (std::abs(shown - oldTotal) > 5.0)
                continue;
            const double newTotal = (std::pow(1.0 + newPercent / 100.0, years) - 1.0) * 100.0;
            const int rounded = qRound(shown) % 10 == 0 ? qRound(newTotal / 10.0) * 10 : qRound(newTotal);
            rebuilt += text.mid(last, match.capturedStart(1) - last);
            rebuilt += QString::number(rounded);
            last = match.capturedEnd(1);
        }
        rebuilt += text.mid(last);
        text = rebuilt;
    }
    return text;
}

}  // namespace

QString LiveQuestionDecision::activeRequest(const QString &speech)
{
    // Only trim an explicit abandonment at a clause boundary. Keep ordinary numeric corrections.
    static const QRegularExpression abandon(
        QStringLiteral(R"((?:^|[.!?,;—\n])\s*(?:actually[, ]+)?(?:skip that|scratch that|never mind|forget that question)(?:[\s,.!?;:—-]+|$))"),
        QRegularExpression::CaseInsensitiveOption);
    auto matches = abandon.globalMatch(speech);
    qsizetype start = 0;
    while (matches.hasNext())
        start = matches.next().capturedEnd();
    return speech.mid(start).trimmed();
}

LiveQuestionDecision LiveQuestionDecision::parse(const QString &json)
{
    const auto decision = QJsonDocument::fromJson(json.toUtf8()).object();
    const auto action = decision.value(QStringLiteral("action")).toString();
    const auto spoken = decision.value(QStringLiteral("spokenAnswer"));
    if (!spoken.isString())
        return {};
    const QString answer = spoken.toString().trimmed();
    if (action == QStringLiteral("answer") && !answer.isEmpty())
        return {Action::Answer, answer};
    if (!answer.isEmpty())
        return {};
    if (action == QStringLiteral("wait"))
        return {Action::Wait, {}};
    if (action == QStringLiteral("context"))
        return {Action::Context, {}};
    return {};
}

QString LiveQuestionDecision::preview(const QString &json)
{
    // Only show prose after an unambiguous action. Decode JSON escapes with
    // Qt, including split Unicode escapes. Never display checks or raw JSON.
    static const QRegularExpression prefix(QStringLiteral(
        R"rx(^\s*\{\s*"action"\s*:\s*"answer"\s*,\s*"spokenAnswer"\s*:\s*"((?:[^"\\]|\\.)*))rx"));
    const auto match = prefix.match(json);
    if (!match.hasMatch())
        return {};
    const QString quoted = QStringLiteral("[\"") + match.captured(1) + QStringLiteral("\"]");
    const auto array = QJsonDocument::fromJson(quoted.toUtf8()).array();
    if (array.isEmpty())
        return {};
    QString answer = array.first().toString();
    // Stop before amounts. Numeric results only belong to the audited final.
    const auto number = spokenAmount.match(answer);
    if (number.hasMatch())
        answer.truncate(number.capturedStart());
    if (match.capturedEnd() == json.size() && !number.hasMatch())
        answer = answer.left(qMax<qsizetype>(0, answer.lastIndexOf(' ')));
    return answer.trimmed();
}

void ConversationState::noteQuestion(qint64 questionId, const QString &question, const QStringList &concepts)
{
    snapshot_.previousQuestion = question;
    snapshot_.currentQuestionId = questionId;
    snapshot_.subject = question.left(180);
    snapshot_.recentConcepts = concepts.mid(0, 8);
    snapshot_.ambiguousReference = false;
    window_.push_back(QStringLiteral("Q: ") + question.left(640));
    while (window_.size() > 8)
        window_.removeFirst();
}

void ConversationState::noteCandidateUtterance(const QString &text)
{
    snapshot_.recentResponse = text.left(600);
    window_.push_back(QStringLiteral("Heard: ") + text.left(240));
    while (window_.size() > 8)
        window_.removeFirst();
}

void ConversationState::appendLiveSpeech(const QString &text)
{
    const QString fragment = text.trimmed();
    if (fragment.isEmpty())
        return;
    if (!pendingSpeech_.isEmpty())
        pendingSpeech_ += QLatin1Char('\n');
    pendingSpeech_ += fragment;
    if (pendingSpeech_.size() > kLiveSpeechLimit)
        pendingSpeech_.remove(0, pendingSpeech_.size() - kLiveSpeechLimit);
}

void ConversationState::finishLiveSpeech()
{
    if (pendingSpeech_.isEmpty())
        return;
    if (!earlierSpeech_.isEmpty())
        earlierSpeech_ += QLatin1Char('\n');
    earlierSpeech_ += pendingSpeech_;
    if (earlierSpeech_.size() > kLiveSpeechLimit)
        earlierSpeech_.remove(0, earlierSpeech_.size() - kLiveSpeechLimit);
    pendingSpeech_.clear();
}

QString ConversationState::resolveFollowUp(const QString &utterance) const
{
    static const QRegularExpression reference(
        QStringLiteral(R"(\b(that (deal|company|asset|transaction|project)|previous|elaborate|its|their|what happened|the downside|the investment thesis|the thesis|why was|and what|what about|how about|you (?:structure|choose|approach|handle|change) (?:it|that)|in that case|why so)\b)"),
        QRegularExpression::CaseInsensitiveOption);
    const bool refers = reference.match(utterance).hasMatch();
    if (!refers)
        return utterance;
    if (snapshot_.previousQuestion.isEmpty() && snapshot_.referencedExperience.isEmpty())
        return utterance;
    return utterance + QStringLiteral(" [context: ") + snapshot_.previousQuestion + QStringLiteral("]");
}

QString ConversationState::compactSummary() const
{
    return window_.join(QStringLiteral("\n")).right(2000);
}

void ConversationState::reset()
{
    snapshot_ = {};
    window_.clear();
    pendingSpeech_.clear();
    earlierSpeech_.clear();
}

QString QuestionTurn::preview(const QString &segment) const
{
    const QString current = segment.simplified();
    if (lead_.isEmpty() || current.startsWith(lead_, Qt::CaseInsensitive))
        return current;
    if (awaitingChoice()) {
        // A decoder may punctuate the stem before the alternatives arrive.
        // Never attach a fresh request or a later conversation to it.
        static const QRegularExpression continuation(
            QStringLiteral(R"(^(?:that|which(?=\s+(?:yield|return|generat|earn|pay|paid|has|had|is|was|offers?))|with|at|yield(?:s|ed|ing)?|return(?:s|ed|ing)?|generat(?:es?|ed|ing)|earn(?:s|ed|ing)?|pay(?:s|ing)?|paid|or|versus|between)\b)"),
            QRegularExpression::CaseInsensitiveOption);
        if (choiceAge_.hasExpired(12000) || (!current.isEmpty() && !continuation.match(current).hasMatch()))
            return current;
        if (current.isEmpty())
            return lead_;
        QString tail = current;
        tail[0] = tail.at(0).toLower();
        static const QRegularExpression verb(QStringLiteral(R"(^(?:yields?|yielded|returns?|returned|generated|generates|earns?|earned|pays|paid)\b)"));
        return lead_ + (verb.match(tail).hasMatch() ? QStringLiteral(" that ") : QStringLiteral(" ")) + tail;
    }
    return (lead_ + QLatin1Char(' ') + current).trimmed();
}

QString QuestionTurn::finish(const QString &segment, bool exactBankMatch)
{
    const QString question = preview(segment);
    reset();
    if (!exactBankMatch && QuestionRecognizer::openChoice(question)) {
        static const QRegularExpression punctuation(QStringLiteral(R"([.?!,…]+$)"));
        lead_ = QString(question).remove(punctuation);
        choiceAge_.start();
        return {};
    }
    static const QRegularExpression unfinished(
        QStringLiteral(R"(\b(and|or|because|if|assuming|given|about|through|with|the|a|your|was|were|would|could|is|are|of|to|can you|tell me|walk me|what was the)[,.?!…]*$)"),
        QRegularExpression::CaseInsensitiveOption);
    const bool asks = QuestionRecognizer::likelyQuestion(question);
    if (!exactBankMatch && (unfinished.match(question).hasMatch() || question.endsWith(QLatin1Char(',')))) {
        lead_ = question.right(2000);
        return {};
    }
    if (exactBankMatch || (asks && question.count(QLatin1Char(' ')) >= 2)
        || (asks && question.endsWith(QLatin1Char('?'))))
        return question;
    return {};
}

bool QuestionRecognizer::openChoice(const QString &utterance)
{
    static const QRegularExpression stem(QStringLiteral(
        R"(\bwould you (?:prefer|(?:prefer to|rather) (?:make|buy|choose|take|invest in|acquire)) (?:an?|the) (?:investment|deal|business|company|asset|fund|project|opportunity)[.?!,…]*$)"),
        QRegularExpression::CaseInsensitiveOption);
    return stem.match(utterance.trimmed()).hasMatch();
}

bool QuestionRecognizer::likelyQuestion(const QString &utterance)
{
    const QString text = utterance.trimmed().toLower();
    if (text.isEmpty())
        return false;
    if (text.endsWith(QLatin1Char('?')))
        return true;
    // Declarations like "I checked how the model worked" are conversation context.
    const QStringList clauses = text.split(QRegularExpression(QStringLiteral("[,.:;!]\\s*|\\s+and\\s+")), Qt::SkipEmptyParts);
    for (const auto &clause : clauses) {
        for (const auto &cue : kQuestionCues)
            if (clause == cue || clause.startsWith(cue + QLatin1Char(' ')))
                return true;
        if (clause.startsWith(QStringLiteral("define ")) || clause.startsWith(QStringLiteral("outline ")))
            return true;
    }
    return false;
}

bool QuestionRecognizer::completeAtPause(const QString &utterance)
{
    return !trailingFragment.match(utterance).hasMatch() && !QuestionTurn{}.finish(utterance, false).isEmpty();
}

bool QuestionRecognizer::quantitative(const QString &utterance)
{
    static const QRegularExpression figures(QStringLiteral(
        R"(\b(?:calculate|compute|how much|how many|what if|percent|basis points|times|multiple|moic|irr|carry|dilution|accretion|plus)\b)"),
        QRegularExpression::CaseInsensitiveOption);
    return spokenAmount.match(utterance).hasMatch() || figures.match(utterance).hasMatch();
}

QuestionRecognizer::Pause QuestionRecognizer::pausePolicy(const QString &utterance, bool saved)
{
    const auto text = utterance.simplified();
    // Punctuation is only a prediction from the decoder. Require a real
    // request and reject unfinished clauses even when they end with '?'.
    static const QRegularExpression unfinished(QStringLiteral(
        R"((?:[,;:…\-]|\.\.\.|\b(?:if|then|than|but|so|whether|including|between|versus|at|in|on|from|for|by|as|after|before|into|and|or|can|did|do|you|we|they|an|it would|let's say|suppose|assume|such as|what about|how about|walk me through|tell me about|project|divided by|multiplied by|plus|minus|times|point|sorry|actually)[.?!]*)$)"),
        QRegularExpression::CaseInsensitiveOption);
    if (text.isEmpty() || unfinished.match(text).hasMatch() || !completeAtPause(text))
        return {};
    static const QRegularExpression explicitAsk(QStringLiteral(
        R"(^(?:(?:okay|ok|so|alright|please|um|uh)[, ]+)*(?:what|when|where|which|who|why|how|can you|could you|would you|did you|have you|describe|define|explain|walk me|tell me|give me|talk about|compare|calculate|compute)\b)"),
        QRegularExpression::CaseInsensitiveOption);
    const bool direct = explicitAsk.match(text).hasMatch();
    if (!saved && (!direct || text.count(' ') < 2))
        return {};
    static const QRegularExpression conditional(QStringLiteral(R"(\b(if|assuming|given|suppose|imagine|unless|except|instead|actually|correction|sorry|i mean|scratch that)\b)"),
                                                 QRegularExpression::CaseInsensitiveOption);
    if (conditional.match(text).hasMatch())
        return {};
    if (quantitative(text))
        return {1150, false};
    if (saved)
        return {350, false};
    const bool strong = text.endsWith('?') && text.count('?') == 1 && text.count(' ') >= 3
        && !text.contains(QStringLiteral(". "));
    return {strong ? 700 : 950, strong};
}

QString QuestionRecognizer::exampleQuestion(const QString &utterance)
{
    // The narrated list has topic headings and explicit filler. Whisper
    // sometimes punctuates a heading and the next premise as one sentence.
    static const QRegularExpression marker(QStringLiteral(R"(\bfiller\s*[,.:]\s+)"),
                                           QRegularExpression::CaseInsensitiveOption);
    const auto questions = recoveryQuestions({QString(utterance).replace(marker, QStringLiteral(". "))});
    return questions.size() == 1 ? questions.front() : QString();
}

QStringList QuestionRecognizer::recoveryQuestions(const QStringList &segments, const QStringList &answered)
{
    static const QRegularExpression boundary(QStringLiteral(R"((?<=[.?!])\s+)"));
    static const QRegularExpression punctuation(QStringLiteral(R"([.?!]$)"));
    static const QRegularExpression filler(
        QStringLiteral(R"(^(?:(?:uh+|um+|okay|alright|so|moving on|anyway[s]?|filler|that's interesting|interesting question)[,.:]?\s+)+)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression setupCue(
        QStringLiteral(R"(^(?:assum(?:e|ing)|given|if|suppose|imagine|let's (?:say|assume)|say|you (?:buy|have|acquire)|(?:the |a |your )?revolver|(?:the |a )?(?:interest rate|commitment fee|capacity|company|business|enterprise value|equity value|entry multiple|exit multiple|EBITDA|net debt))\b)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression correction(
        QStringLiteral(R"(^(?:actually|sorry|i mean|rather|make that)\b)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression dealLead(
        QStringLiteral(R"(\b(?:tell me|walk me|describe)\b.*\b(?:deal|transaction|investment)\b)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression dealFollowUp(
        QStringLiteral(R"(^(?:and )?(?:what|how|why)\b.*\b(?:the (?:investment )?thesis|your (?:role|responsibility)|on that (?:deal|transaction))\b)"),
        QRegularExpression::CaseInsensitiveOption);

    QStringList clauses;
    for (const auto &segment : segments) {
        for (auto clause : segment.simplified().split(boundary, Qt::SkipEmptyParts)) {
            clause.remove(filler);
            if (clause.isEmpty())
                continue;
            if (!clauses.isEmpty() && trailingFragment.match(clauses.last()).hasMatch()
                && !likelyQuestion(QString(clause).remove(punctuation)) && !correction.match(clause).hasMatch()) {
                clauses.last().remove(punctuation);
                clauses.last() += QLatin1Char(' ') + clause;
            } else if (!clauses.isEmpty() && !punctuation.match(clauses.last()).hasMatch()
                       && !likelyQuestion(clause) && !correction.match(clause).hasMatch()) {
                clauses.last() += QLatin1Char(' ') + clause;
            } else {
                clauses.append(clause);
            }
        }
    }

    QStringList candidates;
    QStringList setup;
    bool followsQuestion = false;
    for (const auto &clause : clauses) {
        if (completeAtPause(clause)) {
            if (followsQuestion && dealLead.match(candidates.last()).hasMatch() && dealFollowUp.match(clause).hasMatch())
                candidates.last() += QLatin1Char(' ') + clause;
            else {
                setup.append(clause);
                candidates.append(setup.join(QLatin1Char(' ')));
            }
            setup.clear();
            followsQuestion = true;
        } else if (followsQuestion && correction.match(clause).hasMatch() && !figureTokens(clause).isEmpty()) {
            candidates.last() += QLatin1Char(' ') + clause;
        } else {
            if (setupCue.match(clause).hasMatch())
                setup.append(clause);
            else
                setup.clear();
            followsQuestion = false;
        }
    }

    QSet<QString> seen;
    for (auto text : answered) {
        text = text.simplified().remove(filler);
        seen.insert(Retriever::normalize(text));
    }
    QStringList result;
    for (auto it = candidates.crbegin(); it != candidates.crend() && result.size() < 4; ++it) {
        const QString key = Retriever::normalize(*it);
        if (!seen.contains(key)) {
            seen.insert(key);
            result.append(*it);
        }
    }
    return result;
}

bool QuestionRecognizer::usesCandidateProfile(const QString &utterance)
{
    const QString text = utterance.simplified();
    if (text.isEmpty())
        return false;
    static const QRegularExpression personal(
        QStringLiteral(R"(\b(your|yours|yourself|you're|you've|you'd)\b)"
                       R"(|\btell me about yourself\b)"
                       R"(|\ba deal you\b|\ba transaction you\b|\byou worked\b|\byou led\b)"
                       R"(|\bwhy (do|did|would) you\b)"
                       R"(|\b(have|did) you (work|worked|enjoy|enjoyed|like|liked|build|built|lead|led)\b)"
                       R"(|\byou (worked|led|enjoyed|like|liked|joined|left|built)\b)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression project(QStringLiteral(R"(\b[Pp]roject\s+\p{Lu}[\p{L}]{3,}\b)"));
    return personal.match(text).hasMatch() || project.match(text).hasMatch();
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

bool RefinementValidator::numbersGrounded(const QString &answer, const QString &corpus)
{
    return !containsUnsupportedNumber(answer, corpus);
}

QString RefinementValidator::applyHeardNumbers(const QString &answer, const QString &canonicalQuestion, const QString &heard)
{
    const auto changes = figureChanges(canonicalQuestion, heard);
    if (changes.isEmpty())
        return answer;
    QString out = answer;
    for (int i = 0; i < changes.size(); ++i) {
        const QRegularExpression token(QStringLiteral("(?<![\\d.])") + QRegularExpression::escape(changes.at(i).from) + QStringLiteral("(?!\\d)"),
                                       QRegularExpression::CaseInsensitiveOption);
        out.replace(token, QStringLiteral("\uE000%1\uE001").arg(i));
    }
    for (int i = 0; i < changes.size(); ++i)
        out.replace(QStringLiteral("\uE000%1\uE001").arg(i), changes.at(i).to);
    // Recheck illustrative holding-period comparisons after substituting rates.
    static const QRegularExpression example(QStringLiteral(
        R"((\d+(?:\.\d+)?)% IRR over (\d+) years? (beats) (?:a |an )?(\d+(?:\.\d+)?)% IRR over (\d+) years?)"),
        QRegularExpression::CaseInsensitiveOption);
    const auto match = example.match(out);
    if (match.hasMatch()) {
        const auto multiple = [&](int group) {
            return std::pow(1.0 + match.captured(group).toDouble() / 100.0, match.captured(group + 1).toInt());
        };
        const auto left = multiple(1), right = multiple(4);
        if (qFuzzyCompare(left, right) || left < right)
            out.replace(match.capturedStart(3), match.capturedLength(3),
                        qFuzzyCompare(left, right) ? QStringLiteral("matches") : QStringLiteral("trails"));
    }
    return refreshCompoundGrowth(out, changes);
}

QString RefinementValidator::asGuide(const QString &text)
{
    static const QRegularExpression slot(QStringLiteral("\\{\\{\\s*([A-Za-z0-9_]+)\\s*\\}\\}"));
    QString out;
    int last = 0;
    auto it = slot.globalMatch(text);
    while (it.hasNext()) {
        const auto match = it.next();
        out += text.mid(last, match.capturedStart() - last);
        out += match.captured(1).replace(QLatin1Char('_'), QLatin1Char(' '));
        last = match.capturedEnd();
    }
    out += text.mid(last);
    return out.trimmed();
}

bool RefinementValidator::figuresChanged(const QString &canonicalQuestion, const QString &heard)
{
    QStringList removed;
    QStringList added;
    figureDiff(canonicalQuestion, heard, &removed, &added);
    return !removed.isEmpty() || !added.isEmpty();
}

bool RefinementValidator::honorsHeardFigures(const QString &answer, const QString &canonicalQuestion, const QString &heard)
{
    QStringList removed;
    QStringList added;
    figureDiff(canonicalQuestion, heard, &removed, &added);
    for (const auto &token : added) {
        if (!containsFigure(answer, token))
            return false;
    }
    for (const auto &token : removed) {
        if (containsFigure(answer, token))
            return false;
    }
    return true;
}

bool RefinementValidator::keepsGuideShape(const QString &guide, const QString &spoken)
{
    static const QRegularExpression word(QStringLiteral("[A-Za-z][A-Za-z'’-]{4,}"));
    QStringList anchors;
    auto it = word.globalMatch(guide);
    while (it.hasNext() && anchors.size() < 40) {
        const QString token = it.next().captured(0).toLower();
        if (!anchors.contains(token))
            anchors.push_back(token);
    }
    if (anchors.size() < 4)
        return true;
    const QString haystack = spoken.toLower();
    int hits = 0;
    for (const auto &token : anchors) {
        if (haystack.contains(token))
            ++hits;
    }
    return hits * 100 >= anchors.size() * 55;
}

QString RefinementValidator::figureChangeNote(const QString &canonicalQuestion, const QString &heard)
{
    const auto changes = figureChanges(canonicalQuestion, heard);
    if (!changes.isEmpty()) {
        QStringList parts;
        for (const auto &change : changes)
            parts << QStringLiteral("%1 to %2").arg(change.from, change.to);
        return QStringLiteral("The interviewer changed ") + parts.join(QStringLiteral("; ")) + QLatin1Char('.');
    }
    if (figuresChanged(canonicalQuestion, heard))
        return QStringLiteral("The interviewer changed the figures. Use the heard figures and do not repeat a replaced bank figure.");
    return {};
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
