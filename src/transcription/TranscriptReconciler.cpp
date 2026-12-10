#include "transcription/TranscriptReconciler.h"


#include <QRegularExpression>

namespace ic {
namespace {

QStringList wordsOf(const QString &text)
{
    return text.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
}

bool sameWord(const QString &a, const QString &b)
{
    static const QRegularExpression punctuation(QStringLiteral("[.,?!:;]+$"));
    return QString(a).remove(punctuation).compare(QString(b).remove(punctuation), Qt::CaseInsensitive) == 0;
}

}  // namespace

void TranscriptReconciler::applyDelta(const QString &itemId, const QString &delta, const QString &source)
{
    Q_UNUSED(source);
    partials_[itemId] += delta;
    latestItem_ = itemId;
}

void TranscriptReconciler::applyCompleted(const QString &itemId, const QString &transcript, const QString &source)
{
    partials_.remove(itemId);
    for (auto &segment : committed_) {
        if (segment.itemId == itemId) {
            segment.text = transcript;
            segment.committed = true;
            segment.source = source;
            return;
        }
    }
    committed_.push_back(TranscriptSegment{itemId, transcript, true, source});
    latestItem_ = itemId;
}

QString TranscriptReconciler::interimText() const
{
    return partials_.value(latestItem_);
}

QVector<TranscriptSegment> TranscriptReconciler::committed() const
{
    return committed_;
}

QString TranscriptReconciler::stitch(const QString &prior, const QString &window)
{
    const QStringList priorWords = wordsOf(prior);
    const QStringList windowWords = wordsOf(window);
    if (windowWords.isEmpty())
        return priorWords.join(QLatin1Char(' '));
    if (priorWords.isEmpty())
        return windowWords.join(QLatin1Char(' '));
    // These windows have different audio origins and a short shared boundary.
    // Keep the frozen prefix even if Whisper revises punctuation at that boundary.
    const int limit = qMin(priorWords.size(), windowWords.size());
    for (int count = limit; count > 0; --count) {
        bool matches = true;
        for (int i = 0; i < count; ++i) {
            if (!sameWord(priorWords.at(priorWords.size() - count + i), windowWords.at(i))) {
                matches = false;
                break;
            }
        }
        if (matches)
            return (priorWords.mid(0, priorWords.size() - count) + windowWords).join(QLatin1Char(' '));
    }
    return prior + QLatin1Char(' ') + window;
}

QString TranscriptReconciler::normalizeHeard(const QString &text)
{
    QString out = text;
    out.replace(QRegularExpression(QStringLiteral("\\bebit\\s*da\\b"), QRegularExpression::CaseInsensitiveOption),
                QStringLiteral("EBITDA"));
    out.replace(QRegularExpression(QStringLiteral("\\bebda\\b"), QRegularExpression::CaseInsensitiveOption),
                QStringLiteral("EBITDA"));
    out.replace(QRegularExpression(QStringLiteral("\\bebita\\b"), QRegularExpression::CaseInsensitiveOption),
                QStringLiteral("EBITDA"));
    out.replace(QRegularExpression(QStringLiteral("\\bebida\\b"), QRegularExpression::CaseInsensitiveOption),
                QStringLiteral("EBITDA"));
    return out;
}

void TranscriptReconciler::reset()
{
    partials_.clear();
    committed_.clear();
    latestItem_.clear();
}

}  // namespace ic
