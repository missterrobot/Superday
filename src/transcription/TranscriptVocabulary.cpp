#include "transcription/TranscriptVocabulary.h"

#include <QRegularExpression>
#include <QSet>

namespace ic {
namespace {

// The context word must be present verbatim in both the source and the speech.
// Keep digits, compound names, and adjacent sentences out of fuzzy matching.
const QList<QRegularExpression> &namePatterns()
{
    constexpr auto options = QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption;
    static const QList<QRegularExpression> patterns{
        QRegularExpression(QStringLiteral(
            R"(\b(?<context>project|operation|initiative|deal|program)(?=(?:\h*:\h*|\h+)["“‘']?(?<name>\p{L}{4,40})\b(?![-‐‑]\w|[’'](?!s\b)\w)))"), options),
        QRegularExpression(QStringLiteral(
            R"((?<![\w'-])(?<name>\p{L}{4,40})\h+(?<context>capital|partners|ventures|advisors|bank|university|holdings|investments)\b)"), options),
    };
    return patterns;
}

bool closeSpelling(QStringView a, QStringView b)
{
    if (a.size() > b.size())
        std::swap(a, b);
    if (a.front() != b.front() || b.size() - a.size() > 1)
        return false;
    // Short names need both ends to agree. Allow just one changed,
    // extra or missing letter inside the name.
    if (a.size() == 4 && a.back() != b.back())
        return false;
    qsizetype i = 0;
    while (i < a.size() && a[i] == b[i])
        ++i;
    return i == a.size() || a.sliced(i + (a.size() == b.size() ? 1 : 0)) == b.sliced(i + 1);
}

QString pronunciation(QString word)
{
    // Keep vowels and syllables. Only fold a few common alternate spellings
    // in a known project or organization, never in general conversation.
    static const QRegularExpression hardC(QStringLiteral("c(?=[aou])"));
    word.replace("ph", "f").replace("ck", "k").replace(hardC, "k");
    if (word.endsWith("ey") || word.endsWith("ie")) {
        word.chop(2);
        word.append('i');
    } else if (word.endsWith('y')) {
        word.back() = 'i';
    }
    return word;
}

QString bestName(const QStringList &names, const QString &heard)
{
    const QString folded = heard.toCaseFolded();
    const QString sound = pronunciation(folded);
    QString near;
    bool ambiguous = false;
    for (const auto &name : names) {
        const QString candidate = name.toCaseFolded();
        if (candidate == folded)
            return name;
        if (closeSpelling(candidate, folded) || pronunciation(candidate) == sound) {
            ambiguous = !near.isEmpty();
            near = name;
        }
    }
    return ambiguous ? QString() : near;
}

}  // namespace

TranscriptVocabulary::TranscriptVocabulary(const QString &resume, const QString &talkTrack,
                                           const QString &role, const QString &terminology)
{
    const QString finance = QStringLiteral("Private equity interview. EBITDA, LBO, enterprise value, M&A, "
                                           "accretive or dilutive, PIK interest, DCF, WACC, multiple, capex.");
    prompt_ = finance;
    if (resume.isEmpty() && talkTrack.isEmpty() && role.isEmpty() && terminology.isEmpty())
        return;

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
        QStringLiteral("Ltd"), QStringLiteral("Management"), QStringLiteral("Team"), QStringLiteral("Name"),
        QStringLiteral("Size"), QStringLiteral("Cost"), QStringLiteral("Lead"), QStringLiteral("Manager"),
        QStringLiteral("Finance"), QStringLiteral("Private"), QStringLiteral("Working"), QStringLiteral("Equity"),
        QStringLiteral("Debt"), QStringLiteral("Growth"), QStringLiteral("Human"), QStringLiteral("Venture"),
        QStringLiteral("Deal"), QStringLiteral("Program"), QStringLiteral("Operation"), QStringLiteral("Initiative"),
        QStringLiteral("Investment"), QStringLiteral("Analyst"), QStringLiteral("Associate"),
    };

    QStringList hints;
    QSet<QString> seen;
    const QString prefix = QStringLiteral("Names: ");
    qsizetype budget = 480 - finance.size() - prefix.size();
    auto addHint = [&](const QString &hint) {
        const QString key = hint.toCaseFolded();
        if (hints.size() >= 40 || hint.size() + 2 > budget || seen.contains(key))
            return;
        seen.insert(key);
        hints.append(hint);
        budget -= hint.size() + 2;
    };

    // Scan the entire résumé before spending the prompt budget on incidental
    // capitals. Keep the lookup independent of the prompt's size limit.
    for (const auto &source : {resume, role, talkTrack}) {
        for (const auto &pattern : namePatterns()) {
            auto matches = pattern.globalMatch(source);
            while (matches.hasNext()) {
                const auto match = matches.next();
                const QString name = match.captured(QStringLiteral("name"));
                if (!name.front().isUpper() || blocked.contains(name, Qt::CaseInsensitive))
                    continue;
                const QString context = match.captured(QStringLiteral("context")).toLower();
                auto &names = namesByContext_[context];
                if (names.contains(name, Qt::CaseInsensitive))
                    continue;
                names.append(name);
                QString title = context;
                title[0] = title.front().toUpper();
                const bool labelFirst = match.capturedStart(QStringLiteral("context")) < match.capturedStart(QStringLiteral("name"));
                addHint(labelFirst ? title + QLatin1Char(' ') + name : name + QLatin1Char(' ') + title);
                seen.insert(context);
                seen.insert(name.toCaseFolded());
            }
        }
    }
    static const QRegularExpression word(QStringLiteral(R"(\b\p{Lu}[\p{L}0-9'’]{2,39}\b)"),
                                         QRegularExpression::UseUnicodePropertiesOption);
    // Job descriptions and bank questions supply only recurring acronyms.
    // Never put a job description, answer, or question in the prompt.
    static const QRegularExpression acronym(QStringLiteral(R"(\b[A-Z]{2,7}\b)"));
    QHash<QString, int> frequency;
    auto terms = acronym.globalMatch(terminology);
    int added = 0;
    while (terms.hasNext() && added < 6) {
        const QString token = terms.next().captured();
        if (++frequency[token] == 2 && !blocked.contains(token, Qt::CaseInsensitive)
            && !finance.contains(token) && !seen.contains(token.toLower())) {
            addHint(token);
            ++added;
        }
    }
    for (const auto &source : {role, resume, talkTrack}) {
        auto matches = word.globalMatch(source);
        while (matches.hasNext() && hints.size() < 40 && budget >= 5) {
            const QString token = matches.next().captured();
            if (!blocked.contains(token, Qt::CaseInsensitive))
                addHint(token);
        }
    }
    if (!hints.isEmpty())
        prompt_ = prefix + hints.join(QStringLiteral(", ")) + QStringLiteral(". ") + finance;
}

QString TranscriptVocabulary::resolve(const QRegularExpressionMatch &match) const
{
    const QString context = match.captured(QStringLiteral("context"));
    const auto names = namesByContext_.constFind(context.toLower());
    if (names == namesByContext_.cend())
        return {};
    const QString heard = match.captured(QStringLiteral("name"));
    // Preserve acronyms in otherwise mixed-case speech.
    if (heard == heard.toUpper() && context != context.toUpper() && !names->contains(heard, Qt::CaseInsensitive))
        return {};
    return bestName(*names, heard);
}

QString TranscriptVocabulary::correctNames(const QString &text) const
{
    if (namesByContext_.isEmpty())
        return text;

    QString result = text;
    for (const auto &pattern : namePatterns()) {
        auto matches = pattern.globalMatch(result);
        qsizetype offset = 0;
        while (matches.hasNext()) {
            const auto match = matches.next();
            const QString name = resolve(match);
            if (name.isEmpty())
                continue;
            const QString context = match.captured(QStringLiteral("context"));
            const QString heard = match.captured(QStringLiteral("name"));
            result[match.capturedStart(QStringLiteral("context")) + offset] = context.front().toUpper();
            result.replace(match.capturedStart(QStringLiteral("name")) + offset, heard.size(), name);
            offset += name.size() - heard.size();
        }
    }
    return result;
}

QStringList TranscriptVocabulary::correctSegments(const QStringList &segments) const
{
    if (namesByContext_.isEmpty())
        return segments;
    QStringList joined;
    for (const auto &segment : segments) {
        const QString part = segment.simplified();
        if (part.isEmpty())
            continue;
        // Whisper may split "Project" and "Koji?". Join only a recognized
        // name before Recover treats the second half as a separate question.
        if (!joined.isEmpty()) {
            const QString pair = joined.last().section(' ', -1) + ' ' + part.section(' ', 0, 0);
            bool spansName = false;
            for (const auto &pattern : namePatterns()) {
                const auto match = pattern.match(pair);
                if (match.hasMatch() && !resolve(match).isEmpty()) {
                    spansName = true;
                    break;
                }
            }
            if (spansName) {
                joined.last() += ' ' + part;
                continue;
            }
        }
        joined.append(part);
    }
    for (auto &part : joined)
        part = correctNames(part);
    return joined;
}

}  // namespace ic
