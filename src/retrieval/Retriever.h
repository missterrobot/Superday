#pragma once

#include "persistence/Database.h"

#include <QHash>
#include <QString>
#include <QVector>

namespace ic {

struct RetrievalHit {
    qint64 questionId = 0;
    qint64 answerId = 0;
    QString question;
    QString spoken;
    QString detailed;
    QStringList talkingPoints;
    double score = 0;
    double coverage = 0;
    bool usedSemantic = false;
    bool approved = false;
    bool needsMoreInfo = false;
    QString tier;
};

class Retriever {
public:
    void load(const QVector<QuestionRecord> &questions);
    int size() const { return questions_.size(); }

    static QString normalize(const QString &text);
    // Complete spoken wording, including variants. No substring or similarity matching.
    static QString spokenKey(QString text);
    RetrievalHit savedAnswer(const QString &spokenKey) const;
    RetrievalHit comparisonGuide(const QString &spokenKey) const;
    static QStringList tokens(const QString &text);
    static QVector<float> hashEmbedding(const QString &text, int dimensions = 256);
    static double cosine(const QVector<float> &a, const QVector<float> &b);

    void setTuning(double lexicalWeight, double semanticWeight, double confirm, double gap);
    void setSemanticVectors(const QHash<qint64, QVector<float>> &vectors);
    bool hasSemantic() const { return !semantic_.isEmpty(); }
    bool confirmed(double best, double runnerUp) const;
    bool accepts(const QVector<RetrievalHit> &hits) const;

    QVector<RetrievalHit> search(const QString &utterance, int limit = 5,
                                 const QVector<qint64> &boostQuestionIds = {},
                                 const QVector<float> &querySemantic = {}) const;
    static QVector<RetrievalHit> prefer(const QVector<RetrievalHit> &primary, const QVector<RetrievalHit> &fallback,
                                        double floor = 0.42);
    static bool nearMatch(const QString &heard, const QString &canonical);
    static int sharedTopicWords(const QString &heard, const QString &canonical);

    struct QuestionProjection {
        QString recognized;
        QString predicted;
        QString status = QStringLiteral("identifying");
    };
    static QuestionProjection project(const QString &heard, const QString &canonical, double score);
    static bool confirmedQuestion(const QuestionProjection &projection, double score);

private:
    QVector<QuestionRecord> questions_;
    QHash<QString, qsizetype> savedAnswers_;
    QHash<QString, qsizetype> spokenVariants_;
    QHash<QString, qsizetype> comparisons_;
    QHash<qint64, QVector<float>> embeddings_;
    QHash<qint64, QVector<float>> semantic_;
    double lexicalWeight_ = 0.25;
    double semanticWeight_ = 0.75;
    double confirm_ = 0.80;
    double gap_ = 0.05;
};

class MatchStabilizer {
public:
    void setThresholds(double minimumScore, double improvement);
    RetrievalHit update(const QVector<RetrievalHit> &hits);
    void adopt(const RetrievalHit &hit);
    void reset();
    const RetrievalHit &current() const { return current_; }

private:
    double minimumScore_ = 0.42;
    double improvement_ = 0.12;
    RetrievalHit current_;
};

}  // namespace ic
