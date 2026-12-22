#include "retrieval/Retriever.h"

#include <QHash>
#include <QRegularExpression>
#include <QtMath>
#include <algorithm>

namespace ic {
namespace {

const QStringList kStop = {
    QStringLiteral("the"), QStringLiteral("a"), QStringLiteral("an"), QStringLiteral("to"),
    QStringLiteral("of"), QStringLiteral("and"), QStringLiteral("or"), QStringLiteral("for"),
    QStringLiteral("in"), QStringLiteral("on"), QStringLiteral("with"), QStringLiteral("you"),
    QStringLiteral("your"), QStringLiteral("me"), QStringLiteral("please"), QStringLiteral("can"),
    QStringLiteral("could"), QStringLiteral("would"), QStringLiteral("do"), QStringLiteral("did"),
};

const QStringList kScaffold = {
    QStringLiteral("walk"), QStringLiteral("through"), QStringLiteral("how"), QStringLiteral("what"),
    QStringLiteral("why"), QStringLiteral("when"), QStringLiteral("where"), QStringLiteral("tell"),
    QStringLiteral("about"), QStringLiteral("describe"), QStringLiteral("explain"), QStringLiteral("into"),
    QStringLiteral("from"), QStringLiteral("does"), QStringLiteral("this"), QStringLiteral("that"),
    QStringLiteral("there"), QStringLiteral("their"), QStringLiteral("them"), QStringLiteral("been"),
    QStringLiteral("have"), QStringLiteral("has"), QStringLiteral("had"), QStringLiteral("will"),
    QStringLiteral("just"), QStringLiteral("like"), QStringLiteral("also"), QStringLiteral("than"),
    QStringLiteral("then"), QStringLiteral("which"), QStringLiteral("who"), QStringLiteral("our"),
    QStringLiteral("out"), QStringLiteral("any"), QStringLiteral("some"), QStringLiteral("such"),
    QStringLiteral("not"), QStringLiteral("but"), QStringLiteral("its"), QStringLiteral("it"),
    QStringLiteral("are"), QStringLiteral("was"), QStringLiteral("were"), QStringLiteral("is"),
};

// A second, conservative lookup for spoken equivalents. Keep the entire
// request, including direction, assumptions, extra asks and numeric terms.
QString spokenVariant(QString key)
{
    static const QRegularExpression preamble(
        R"(^(?:(?:okay|ok|so|alright|please|anyways?|moving on|that (?:is|s) interesting|interesting question) )+)");
    static const QRegularExpression courtesy(
        R"(^(?:can|could|would) you (?:please )?(?=walk me|tell me|explain|describe|give me|outline|compare|define))");
    static const QRegularExpression buyout(R"(\b(?:an? )?(?:leveraged buyout|lbo)\b)");
    static const QRegularExpression mergers(R"(\b(?:m and a|mergers and acquisitions)\b)");
    static const QRegularExpression dcf(R"(\bdiscounted cash flow\b)");
    static const QRegularExpression wacc(R"(\bweighted average cost of capital\b)");
    static const QRegularExpression process(R"(^how does (.+) work step by step(?= |$))");
    static const QRegularExpression overview(R"(^walk me through (?:the mechanics of |step by step ))");
    static const QRegularExpression span(
        R"( from (?:the )?(?:initial )?(?:purchase price|purchase|entry) (?:to|through) (?:the )?(?:eventual )?exit$)");
    static const QRegularExpression progressive(R"(^(imagine [a-z ]{2,72}) (?:is|are) (?=(?:[a-z]+ly )?[a-z]+ing\b))");
    key.remove(preamble);
    key.remove(courtesy);
    key.replace(buyout, QStringLiteral("lbo"));
    key.replace(mergers, QStringLiteral("m a"));
    key.replace(dcf, QStringLiteral("dcf"));
    key.replace(wacc, QStringLiteral("wacc"));
    key.replace(process, QStringLiteral("walk me through \\1"));
    key.replace(overview, QStringLiteral("walk me through "));
    key.replace(span, QStringLiteral(" from entry to exit"));
    key.replace(progressive, QStringLiteral("\\1 "));
    return key;
}

// A changed IRR pair can reuse the comparison guide. Keep every other
// condition, including units, and never collapse unrelated math problems.
QString comparisonKey(const QString &spoken)
{
    if (spoken.count(QStringLiteral("percent irr")) != 2 || spoken.contains(QStringLiteral("minus")))
        return {};
    static const QRegularExpression rate(QStringLiteral(R"(\b(\d+(?: point \d+)?) percent irr\b)"));
    auto matches = rate.globalMatch(spoken);
    if (!matches.hasNext())
        return {};
    const auto a = matches.next();
    if (!matches.hasNext())
        return {};
    const auto b = matches.next();
    if (a.captured(1) == b.captured(1))
        return {};
    const auto key = spokenVariant(spoken).replace(rate, QStringLiteral("percent irr"));
    static const QRegularExpression digit(QStringLiteral(R"(\d)"));
    return digit.match(key).hasMatch() ? QString() : key;
}

QStringList contentTokens(const QStringList &tokens)
{
    QStringList out;
    for (const auto &token : tokens) {
        if (!kScaffold.contains(token))
            out.push_back(token);
    }
    return out;
}

bool sameToken(const QString &a, const QString &b)
{
    if (a == b)
        return true;
    if (a.size() >= 4 && a + QLatin1Char('s') == b)
        return true;
    if (b.size() >= 4 && b + QLatin1Char('s') == a)
        return true;
    return false;
}

int coveredCount(const QStringList &needles, const QStringList &haystack)
{
    int count = 0;
    for (const auto &needle : needles) {
        for (const auto &hay : haystack) {
            if (sameToken(needle, hay)) {
                ++count;
                break;
            }
        }
    }
    return count;
}

RetrievalHit hitFor(const QuestionRecord &question)
{
    RetrievalHit hit;
    hit.questionId = question.id;
    hit.answerId = question.answerId;
    hit.question = question.canonical;
    hit.spoken = question.spoken;
    hit.detailed = question.detailed;
    hit.talkingPoints = question.talkingPoints;
    hit.approved = question.approved;
    hit.needsMoreInfo = question.needsMoreInfo;
    hit.tier = question.tier;
    return hit;
}

}  // namespace

QString Retriever::normalize(const QString &text)
{
    static const QRegularExpression punctuation(QStringLiteral("[^a-z0-9\\s]"));
    static const QRegularExpression spaces(QStringLiteral("\\s+"));
    QString out = text.toLower();
    out.replace(punctuation, QStringLiteral(" "));
    out.replace(spaces, QStringLiteral(" "));
    return out.trimmed();
}

QString Retriever::spokenKey(QString text)
{
    // Tolerate a restart without dropping any substantive words or changing figures.
    static const QRegularExpression initials(R"(\b([a-z])\s*[. ]\s*(?=[a-z]\b))");
    static const QRegularExpression millions(R"((\d)\s*mm?\b)");
    static const QRegularExpression negative(R"([-−]\s*(?=\$?\d))");
    static const QRegularExpression decimal(R"((?<=\d)\.(?=\d))");
    static const QRegularExpression filler(R"(\b(?:uh+|um+|erm+)\b)");
    static const QRegularExpression opener(R"(^(?:(?:okay|ok|so|alright|please) )+)");
    static const QRegularExpression restart(R"(\b([a-z]+(?: [a-z]+){0,3})(?: \1)+\b)");
    text = text.toLower();
    text.replace(QStringLiteral("résumé"), QStringLiteral("resume"));
    text.replace(initials, QStringLiteral("\\1"));
    text.replace(millions, QStringLiteral("\\1 million"));
    text.replace(negative, QStringLiteral(" minus "));
    text.replace(decimal, QStringLiteral(" point "));
    text.replace(QChar(0x00d7), QLatin1Char('x'));
    text.replace('%', QStringLiteral(" percent "));
    text.replace('+', QStringLiteral(" plus "));
    text.replace(filler, QStringLiteral(" "));
    text = normalize(text);
    text.remove(opener);
    text.replace(restart, QStringLiteral("\\1"));
    return text;
}

RetrievalHit Retriever::savedAnswer(const QString &spokenKey) const
{
    auto exact = savedAnswers_.constFind(spokenKey);
    const auto index = exact != savedAnswers_.cend() ? exact.value() : spokenVariants_.value(spokenVariant(spokenKey), -1);
    if (index < 0)
        return {};
    auto hit = hitFor(questions_[index]);
    hit.score = hit.coverage = 1;
    return hit;
}

RetrievalHit Retriever::comparisonGuide(const QString &spokenKey) const
{
    const auto index = comparisons_.value(comparisonKey(spokenKey), -1);
    if (index < 0)
        return {};
    auto hit = hitFor(questions_[index]);
    hit.score = hit.coverage = 1;
    return hit;
}

QStringList Retriever::tokens(const QString &text)
{
    QStringList out;
    for (const auto &token : normalize(text).split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        if (token.size() < 2 || kStop.contains(token))
            continue;
        out.push_back(token);
    }
    return out;
}

QVector<float> Retriever::hashEmbedding(const QString &text, int dimensions)
{
    QVector<float> vector(dimensions, 0.f);
    const auto words = tokens(text);
    if (words.isEmpty())
        return vector;
    for (const auto &word : words) {
        const uint hash = qHash(word);
        const int index = int(hash % uint(dimensions));
        const float sign = (hash & 1u) ? 1.f : -1.f;
        vector[index] += sign;
    }
    double norm = 0;
    for (float value : vector)
        norm += double(value) * double(value);
    norm = std::sqrt(norm);
    if (norm > 0) {
        for (float &value : vector)
            value = float(double(value) / norm);
    }
    return vector;
}

double Retriever::cosine(const QVector<float> &a, const QVector<float> &b)
{
    if (a.size() != b.size() || a.isEmpty())
        return 0;
    double dot = 0;
    for (int i = 0; i < a.size(); ++i)
        dot += double(a.at(i)) * double(b.at(i));
    return dot;
}

void Retriever::load(const QVector<QuestionRecord> &questions)
{
    questions_ = questions;
    embeddings_.clear();
    savedAnswers_.clear();
    spokenVariants_.clear();
    comparisons_.clear();
    for (qsizetype i = 0; i < questions_.size(); ++i) {
        const auto &question = questions_[i];
        const auto index = [&](const QString &phrase) {
            if (question.spoken.trimmed().isEmpty() || question.needsMoreInfo)
                return;
            const auto key = spokenKey(phrase);
            if (key.isEmpty())
                return;
            // An ambiguous phrasing belongs on the ordinary matching path.
            const auto insert = [i](auto &map, const QString &phraseKey) {
                map.insert(phraseKey, map.value(phraseKey, i) == i ? i : -1);
            };
            insert(savedAnswers_, key);
            insert(spokenVariants_, spokenVariant(key));
            const auto comparison = comparisonKey(key);
            if (!comparison.isEmpty() && !comparisonKey(spokenKey(question.canonical)).isEmpty())
                insert(comparisons_, comparison);
        };
        index(question.canonical);
        QString corpus = question.canonical;
        for (const auto &variant : question.variants) {
            index(variant);
            corpus += QLatin1Char(' ') + variant;
        }
        embeddings_.insert(question.id, hashEmbedding(corpus));
    }
}

void Retriever::setTuning(double lexicalWeight, double semanticWeight, double confirm, double gap)
{
    lexicalWeight_ = qBound(0.0, lexicalWeight, 1.0);
    semanticWeight_ = qBound(0.0, semanticWeight, 1.0);
    confirm_ = qBound(0.0, confirm, 1.0);
    gap_ = qBound(0.0, gap, 1.0);
}

void Retriever::setSemanticVectors(const QHash<qint64, QVector<float>> &vectors)
{
    semantic_ = vectors;
}

bool Retriever::confirmed(double best, double runnerUp) const
{
    if (best + 1e-9 < confirm_)
        return false;
    if (runnerUp > 0.0 && best - runnerUp + 1e-9 < gap_)
        return false;
    return true;
}

bool Retriever::accepts(const QVector<RetrievalHit> &hits) const
{
    if (hits.isEmpty() || hits.first().question.isEmpty())
        return false;
    const auto &hit = hits.first();
    return hit.usedSemantic ? confirmed(hit.score, hits.size() > 1 ? hits.at(1).score : 0)
                            : hit.score >= 0.66;
}

QVector<RetrievalHit> Retriever::search(const QString &utterance, int limit,
                                        const QVector<qint64> &boostQuestionIds,
                                        const QVector<float> &querySemantic) const
{
    const auto queryTokens = tokens(utterance);
    const auto normalized = normalize(utterance);
    const auto queryVector = hashEmbedding(utterance);
    QVector<RetrievalHit> hits;
    if (queryTokens.isEmpty())
        return hits;
    double bestMeaning = 0, secondMeaning = 0;
    qint64 bestMeaningId = 0;
    for (const auto &question : questions_) {
        // Each embedding describes the whole question, shared by its variants.
        const auto stored = semantic_.value(question.id);
        const bool embedded = !querySemantic.isEmpty() && stored.size() == querySemantic.size();
        const double similarity = qMax(0.0, embedded ? cosine(querySemantic, stored)
                                                    : cosine(queryVector, embeddings_.value(question.id)));
        if (embedded && similarity > bestMeaning) {
            secondMeaning = bestMeaning;
            bestMeaning = similarity;
            bestMeaningId = question.id;
        } else if (embedded) {
            secondMeaning = qMax(secondMeaning, similarity);
        }
        QStringList candidates{question.canonical};
        candidates += question.variants;
        double score = 0;
        double coverage = 0;
        bool hitUsesSemantic = false;
        for (const auto &candidate : candidates) {
            const auto questionTokens = tokens(candidate);
            if (questionTokens.isEmpty())
                continue;
            int overlap = 0;
            for (const auto &token : queryTokens) {
                if (questionTokens.contains(token))
                    ++overlap;
            }
            const double candidateCoverage = double(overlap) / double(questionTokens.size());
            double candidateScore = 0;
            bool usedSemantic = false;
            if (normalized == normalize(candidate)) {
                candidateScore = 0.99;
            } else if (queryTokens.size() < 3) {
                candidateScore = 0;
            } else {
                const double lexical = double(overlap) / double(queryTokens.size());
                usedSemantic = embedded;
                if (usedSemantic) {
                    const double weight = lexicalWeight_ + semanticWeight_;
                    candidateScore = weight > 0 ? (lexicalWeight_ * lexical + semanticWeight_ * similarity) / weight : similarity;
                } else {
                    candidateScore = lexical * 0.62 + similarity * 0.38;
                }
            }
            if (candidateScore > score) {
                score = candidateScore;
                coverage = candidateCoverage;
                hitUsesSemantic = usedSemantic;
            }
        }
        if (score <= 0)
            continue;
        if (question.approved)
            score += 0.05;
        if (boostQuestionIds.contains(question.id))
            score += 0.08;
        if (score < 0.2)
            continue;
        auto hit = hitFor(question);
        hit.score = qMin(score, 1.0);
        hit.coverage = coverage;
        hit.usedSemantic = hitUsesSemantic;
        hits.push_back(hit);
    }
    std::sort(hits.begin(), hits.end(), [](const RetrievalHit &a, const RetrievalHit &b) {
        if (qFuzzyCompare(a.score, b.score))
            return a.approved > b.approved;
        return a.score > b.score;
    });
    // Low word overlap is expected for paraphrases. Only use the stronger
    // meaning score when both rankings agree and both leads are decisive.
    if (!hits.isEmpty() && hits.first().usedSemantic && hits.first().questionId == bestMeaningId
        && semanticWeight_ > lexicalWeight_ && bestMeaning >= confirm_
        && hits.first().score < confirm_ && hits.first().score >= confirm_ - 0.10) {
        const double margin = qMax(0.12, gap_ * 2);
        const auto &top = hits.first();
        static const QRegularExpression sensitive(
            QStringLiteral(R"(\d|[%$]|\b(?:no|not|never|without|except|instead|avoid|least|worst|calculate|compute|irr|moic)\b)"),
            QRegularExpression::CaseInsensitiveOption);
        if (bestMeaning - secondMeaning >= margin && (hits.size() == 1 || top.score - hits[1].score >= margin)
            && !sensitive.match(utterance).hasMatch() && !sensitive.match(top.question).hasMatch()
            && sharedTopicWords(utterance, top.question) > 0)
            hits.first().score = bestMeaning;
    }
    if (hits.size() > limit)
        hits.resize(limit);
    return hits;
}

int Retriever::sharedTopicWords(const QString &heard, const QString &canonical)
{
    auto words = contentTokens(tokens(heard));
    words.removeDuplicates();
    words.removeAll(QStringLiteral("million"));
    return coveredCount(words, contentTokens(tokens(canonical)));
}

bool Retriever::nearMatch(const QString &heard, const QString &canonical)
{
    if (normalize(heard) == normalize(canonical))
        return true;
    const auto words = [](QString text) {
        text.replace(QRegularExpression(QStringLiteral("(?i)\\bm\\s*&\\s*a\\b")), QStringLiteral("ma"));
        static const QStringList filler{
            QStringLiteral("have"), QStringLiteral("having"), QStringLiteral("had"),
            QStringLiteral("amounts"), QStringLiteral("amount"), QStringLiteral("very"),
            QStringLiteral("really"), QStringLiteral("just"), QStringLiteral("some"),
            QStringLiteral("much"), QStringLiteral("many"), QStringLiteral("also"),
            QStringLiteral("still"), QStringLiteral("actually"),
        };
        QStringList out;
        for (const auto &token : contentTokens(tokens(text))) {
            if (!filler.contains(token))
                out.push_back(token);
        }
        return out;
    };
    const auto left = words(heard);
    const auto right = words(canonical);
    if (left.size() < 3 || right.size() < 3)
        return false;
    const int heardCovered = coveredCount(left, right);
    const int canonicalCovered = coveredCount(right, left);
    return heardCovered * 10 >= left.size() * 7 && canonicalCovered * 10 >= right.size() * 7;
}

QVector<RetrievalHit> Retriever::prefer(const QVector<RetrievalHit> &primary, const QVector<RetrievalHit> &fallback,
                                        double floor)
{
    if (!primary.isEmpty() && primary.first().score >= floor && primary.first().coverage >= 0.6
        && (fallback.isEmpty() || primary.first().score + 0.08 >= fallback.first().score))
        return primary;
    return fallback;
}

Retriever::QuestionProjection Retriever::project(const QString &heard, const QString &canonical, double score)
{
    QuestionProjection out;
    const QStringList words = canonical.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    const QString heardNorm = normalize(heard);
    int matched = 0;
    if (!words.isEmpty() && !heardNorm.isEmpty()) {
        for (int i = 0; i < words.size(); ++i) {
            const QString prefix = normalize(words.mid(0, i + 1).join(QLatin1Char(' ')));
            if (prefix.isEmpty())
                continue;
            if (!heardNorm.startsWith(prefix))
                break;
            matched = i + 1;
        }
    }
    if (matched >= 4 && matched < words.size() && score >= 0.35) {
        out.recognized = words.mid(0, matched).join(QLatin1Char(' '));
        out.predicted = words.mid(matched).join(QLatin1Char(' '));
        out.status = QStringLiteral("projected");
        return out;
    }
    if (matched == words.size() && matched > 0 && score >= 0.42) {
        out.recognized = words.join(QLatin1Char(' '));
        out.status = QStringLiteral("matched");
        return out;
    }
    if (score >= 0.55 && !canonical.trimmed().isEmpty()) {
        out.predicted = canonical.trimmed();
        out.status = QStringLiteral("projected");
        return out;
    }
    return out;
}

bool Retriever::confirmedQuestion(const QuestionProjection &projection, double score)
{
    if (projection.status == QLatin1String("matched") && score >= 0.42)
        return true;
    return projection.status == QLatin1String("projected") && !projection.recognized.isEmpty() && score >= 0.5;
}

void MatchStabilizer::setThresholds(double minimumScore, double improvement)
{
    minimumScore_ = minimumScore;
    improvement_ = improvement;
}

RetrievalHit MatchStabilizer::update(const QVector<RetrievalHit> &hits)
{
    if (hits.isEmpty() || hits.first().score < minimumScore_) {
        if (current_.score > 0 && (hits.isEmpty() || hits.first().score + 0.08 < current_.score))
            return current_;
        if (hits.isEmpty() || hits.first().score < minimumScore_ * 0.85) {
            current_ = {};
            return current_;
        }
    }
    const RetrievalHit &best = hits.first();
    if (current_.questionId == 0 || best.questionId == current_.questionId
        || best.score >= current_.score + improvement_) {
        current_ = best;
    }
    return current_;
}

void MatchStabilizer::adopt(const RetrievalHit &hit)
{
    current_ = hit;
}

void MatchStabilizer::reset()
{
    current_ = {};
}

}  // namespace ic
