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

}  // namespace

QString Retriever::normalize(const QString &text)
{
    QString out = text.toLower();
    out.replace(QRegularExpression(QStringLiteral("[^a-z0-9\\s]")), QStringLiteral(" "));
    out.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
    return out.trimmed();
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
    for (const auto &question : questions_) {
        QString text = question.canonical;
        QString corpus = text;
        for (const auto &variant : question.variants)
            corpus += QLatin1Char(' ') + variant;
        embeddings_.insert(question.id, hashEmbedding(corpus));
    }
}

QVector<RetrievalHit> Retriever::search(const QString &utterance, int limit,
                                        const QVector<qint64> &boostQuestionIds) const
{
    const auto queryTokens = tokens(utterance);
    const auto queryVector = hashEmbedding(utterance);
    QVector<RetrievalHit> hits;
    if (queryTokens.isEmpty())
        return hits;
    for (const auto &question : questions_) {
        QStringList candidates{question.canonical};
        candidates += question.variants;
        double score = 0;
        for (const auto &candidate : candidates) {
            const auto questionTokens = tokens(candidate);
            if (questionTokens.isEmpty())
                continue;
            int overlap = 0;
            for (const auto &token : queryTokens) {
                if (questionTokens.contains(token))
                    ++overlap;
            }
            double candidateScore = 0;
            if (normalize(utterance) == normalize(candidate)) {
                candidateScore = 0.99;
            } else if (queryTokens.size() < 3) {
                candidateScore = 0;
            } else {
                const double lexical = double(overlap) / double(queryTokens.size());
                const double semantic = qMax(0.0, cosine(queryVector, embeddings_.value(question.id)));
                candidateScore = lexical * 0.62 + semantic * 0.38;
            }
            score = qMax(score, candidateScore);
        }
        if (score <= 0)
            continue;
        if (question.approved)
            score += 0.05;
        if (boostQuestionIds.contains(question.id))
            score += 0.08;
        if (score < 0.2)
            continue;
        RetrievalHit hit;
        hit.questionId = question.id;
        hit.answerId = question.answerId;
        hit.question = question.canonical;
        hit.spoken = question.spoken;
        hit.detailed = question.detailed;
        hit.talkingPoints = question.talkingPoints;
        hit.score = qMin(score, 1.0);
        hit.approved = question.approved;
        hit.needsMoreInfo = question.needsMoreInfo;
        hit.tier = question.tier;
        hits.push_back(hit);
    }
    std::sort(hits.begin(), hits.end(), [](const RetrievalHit &a, const RetrievalHit &b) {
        if (qFuzzyCompare(a.score, b.score))
            return a.approved > b.approved;
        return a.score > b.score;
    });
    if (hits.size() > limit)
        hits.resize(limit);
    return hits;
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
