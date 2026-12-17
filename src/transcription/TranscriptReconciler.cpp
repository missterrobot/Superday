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

QString TranscriptReconciler::trimRepeatedTail(const QString &text)
{
    // A decoder loop can start mid-clause at an audio window boundary.
    static const QRegularExpression repeatedTail(
        QStringLiteral(R"(\s+([\p{L}][\p{L}&'-]*)(?:\s*,\s*\1){4,}\s*[.!?…,]*$)"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    const QString heard = text.trimmed();
    const auto match = repeatedTail.match(heard);
    return match.hasMatch() ? heard.left(match.capturedStart()).trimmed() : heard;
}

void TranscriptReconciler::reset()
{
    partials_.clear();
    committed_.clear();
    latestItem_.clear();
}

QString TranscriptReconciler::figureConflict(const QString &primary, const QString &alternate)
{
    // Only compare aligned amounts/rates. A missing digit token should never
    // shift the rest of a sentence into a series of bogus substitutions.
    static const QRegularExpression amount(
        QStringLiteral(R"((?:\$\s*)?(\d[\d,]*(?:\.\d+)?)\s*(million\b|billion\b|thousand\b|[mbk]\b|%|percent\b|basis points\b|bps\b|times\b|x\b|×))"),
        QRegularExpression::CaseInsensitiveOption);
    const auto figures = [](const QString &text) {
        QList<QPair<QString, double>> values;
        auto matches = amount.globalMatch(text);
        while (matches.hasNext()) {
            auto match = matches.next();
            QString unit = match.captured(2).toLower();
            if (unit == "m") unit = "million";
            if (unit == "b") unit = "billion";
            if (unit == "k") unit = "thousand";
            if (unit == "percent") unit = "%";
            if (unit == "basis points") unit = "bps";
            if (unit == "×" || unit == "times") unit = "x";
            values.append({unit, match.captured(1).remove(',').toDouble()});
        }
        return values;
    };
    const auto a = figures(primary);
    const auto b = figures(alternate);
    if (a.size() != b.size())
        return {};
    QStringList conflicts;
    for (qsizetype i = 0; i < a.size(); ++i) {
        if (a[i].first != b[i].first)
            return {};
        if (a[i].second != b[i].second)
            conflicts << QStringLiteral("%1 or %2 %3").arg(QString::number(a[i].second, 'g', 12),
                         QString::number(b[i].second, 'g', 12), a[i].first);
    }
    return conflicts.mid(0, 3).join(QStringLiteral(", "));
}

QString TranscriptReconciler::promptFromText(const QString &text)
{
    static const QStringList blocked{
        QStringLiteral("The"), QStringLiteral("This"), QStringLiteral("That"), QStringLiteral("And"),
        QStringLiteral("For"), QStringLiteral("With"), QStringLiteral("From"), QStringLiteral("Your"),
        QStringLiteral("What"), QStringLiteral("When"), QStringLiteral("Where"), QStringLiteral("Why"),
        QStringLiteral("How"), QStringLiteral("Can"), QStringLiteral("Could"), QStringLiteral("Would"),
        QStringLiteral("Should"), QStringLiteral("Walk"), QStringLiteral("Through"), QStringLiteral("Project"),
        QStringLiteral("Tell"), QStringLiteral("About"), QStringLiteral("Describe"), QStringLiteral("Please"),
        QStringLiteral("Experience"), QStringLiteral("Education"), QStringLiteral("Skills"), QStringLiteral("Summary"),
        QStringLiteral("Work"), QStringLiteral("Role"), QStringLiteral("Company"), QStringLiteral("University"),
        QStringLiteral("College"), QStringLiteral("School"), QStringLiteral("January"), QStringLiteral("February"),
        QStringLiteral("March"), QStringLiteral("April"), QStringLiteral("May"), QStringLiteral("June"),
        QStringLiteral("July"), QStringLiteral("August"), QStringLiteral("September"), QStringLiteral("October"),
        QStringLiteral("November"), QStringLiteral("December"), QStringLiteral("Inc"), QStringLiteral("LLC"),
        QStringLiteral("Ltd"),
    };
    QStringList names;
    static const QRegularExpression word(QStringLiteral("[A-Za-z][A-Za-z0-9'’]{1,}"));
    auto matches = word.globalMatch(text);
    while (matches.hasNext()) {
        const QString token = matches.next().captured();
        if (!token.at(0).isUpper() || token.size() < 3 || blocked.contains(token))
            continue;
        bool seen = false;
        for (const auto &name : names) {
            if (name.compare(token, Qt::CaseInsensitive) == 0) {
                seen = true;
                break;
            }
        }
        if (!seen)
            names.push_back(token);
        if (names.size() == 40)
            break;
    }
    const QString finance = QStringLiteral("Private equity interview. EBITDA, LBO, enterprise value, M&A, multiple, capex.");
    if (names.isEmpty())
        return finance;
    return (QStringLiteral("Names: ") + names.join(QStringLiteral(", ")) + QStringLiteral(". ") + finance).left(480);
}

}  // namespace ic
