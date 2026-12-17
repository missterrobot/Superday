#include "development/DevelopmentChecks.h"
#include "retrieval/Retriever.h"
#include "conversation/TalkTrackTemplates.h"
#include "conversation/Conversation.h"

#include <QDir>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace ic {
namespace {

bool matchesQuestion(const QString &heard, const QString &question)
{
    const auto candidate = Retriever::spokenKey(question);
    if (candidate == heard)
        return true;
    static const QRegularExpression number(QStringLiteral(R"(\b\d+\b)"));
    auto figures = number.globalMatch(candidate);
    const auto words = heard.split(QLatin1Char(' '));
    while (figures.hasNext()) {
        if (!words.contains(figures.next().captured()))
            return false;
    }
    if (candidate.size() >= 12 && (QLatin1Char(' ') + heard + QLatin1Char(' ')).contains(QLatin1Char(' ') + candidate + QLatin1Char(' ')))
        return true;
    return Retriever::nearMatch(heard, candidate);
}

QString money(const QString &amount)
{
    const auto literal = QRegularExpression::escape(amount) +
        (amount.contains('.') ? QStringLiteral("0*") : QStringLiteral(R"((?:\.0+)?)"));
    return QStringLiteral(R"((?<![\d.\-$])\$?%1(?!\d|\.\d)\s*(?:million\b|mm?\b|(?=\s|[.,;]|$))(?!\s*(?:billion|thousand|%|percent|times|x\b)))")
        .arg(literal);
}

QString multiple(const QString &amount)
{
    return QStringLiteral(R"((?<![\d.\-])%1\s*(?:x\b|×|times\b))").arg(QRegularExpression::escape(amount) + "0*");
}

const QString irr = QStringLiteral(R"(\b11\.(?:8(?:[0-4]\d*)?|79\d*)\s*(?:%|percent))");
const QString zeroCarry = QStringLiteral(R"((?:\bzero|\bno|(?<![\d.])\$?0(?:\.0+)?m?)\s+(?:in )?(?:carried interest|carry)|carry.{0,18}(?:zero|\$0\b)|(?:doesn't|does not|won't) (?:earn|get|receive) (?:any )?carry)");

} // namespace

QString DevelopmentCase::recordingPath(const QString &root) const
{
    const QString folder = QStringLiteral("Question %1").arg(scenario);
    const QString name = turn ? QStringLiteral("Follow-up %1").arg(turn) : folder;
    return QDir(root).filePath(folder + QLatin1Char('/') + name + QStringLiteral(".wav"));
}

bool DevelopmentCase::heard(const QString &text) const
{
    const auto key = Retriever::spokenKey(text);
    if (key.isEmpty())
        return false;
    if (key == Retriever::spokenKey(question))
        return true;
    return std::any_of(variants.cbegin(), variants.cend(), [&](const auto &variant) {
        return key == Retriever::spokenKey(variant);
    });
}

bool DevelopmentCase::correctSource(const QString &actual, qint64 matchedId) const
{
    return actual == expectedSource && matchedId == questionId;
}

bool DevelopmentCase::resembles(const QString &text) const
{
    const auto normalized = Retriever::spokenKey(text);
    if (normalized.isEmpty())
        return false;
    if (matchesQuestion(normalized, question))
        return true;
    for (const auto &variant : variants) {
        if (matchesQuestion(normalized, variant))
            return true;
    }
    return false;
}

bool DevelopmentCase::accepts(const QString &answer, const QString &heardQuestion) const
{
    if (answer.trimmed().isEmpty() || (!scenario && !heardQuestion.isEmpty() && !heard(heardQuestion)))
        return false;
    if (requirements.isEmpty())
        return answer.simplified().compare(expected.simplified(), Qt::CaseInsensitive) == 0;
    QString text = answer.toLower().simplified();
    text.replace(QChar(0x2212), QLatin1Char('-'));
    text.replace(QChar(0x2019), QLatin1Char('\''));
    // A correct carry amount alone is insufficient if the contributions did not reconcile.
    if (scenario == 5 && turn == 0 && heardQuestion.contains(QRegularExpression(money("19"), QRegularExpression::CaseInsensitiveOption))
        && (!text.contains(QRegularExpression(money("90")))
            || !text.contains(QRegularExpression(R"(\bif\b|assum|provided|impli|reconcil|would need|would have to)"))))
        return false;
    // A rejected figure in an explanation is not the proposed answer.
    text.remove(QRegularExpression(R"(\b(?:not|isn't|rather than|instead of)\s+\$?\d+(?:\.\d+)?)"));
    for (const auto &requirement : requirements) {
        if (!QRegularExpression(requirement).match(text).hasMatch())
            return false;
    }
    return true;
}

QVector<DevelopmentCase> developmentScript(const QVector<QuestionRecord> &rows)
{
    QVector<DevelopmentCase> result;
    QVector<const QuestionRecord *> candidates;
    QSet<QString> tracks, bank;
    for (const auto &row : rows) {
        const bool talk = row.tier == QStringLiteral("talk_track");
        auto &index = talk ? tracks : bank;
        index.insert(Retriever::spokenKey(row.canonical));
        for (const auto &variant : row.variants)
            index.insert(Retriever::spokenKey(variant));
        if (talk && (incompleteTalkTrack(row.category, row.spoken) || (row.category=="opportunity" && !row.approved)))
            continue;
        if (!row.canonical.trimmed().isEmpty() && !row.spoken.trimmed().isEmpty()
            && !row.spoken.contains(QStringLiteral("[fill in"), Qt::CaseInsensitive)
            && !row.needsMoreInfo)
            candidates.append(&row);
    }
    std::stable_sort(candidates.begin(), candidates.end(), [](const auto *a, const auto *b) {
        if (a->approved != b->approved)
            return a->approved;
        const auto lengthPenalty = [](const auto *item) { return qAbs(item->canonical.size() - 65); };
        return lengthPenalty(a) < lengthPenalty(b);
    });
    const auto shared = [](const QuestionRecord &row, const QSet<QString> &index) {
        if (index.contains(Retriever::spokenKey(row.canonical)))
            return true;
        return std::any_of(row.variants.cbegin(), row.variants.cend(), [&](const auto &variant) {
            return !variant.trimmed().isEmpty() && index.contains(Retriever::spokenKey(variant));
        });
    };
    for (const QString &tier : {QStringLiteral("talk_track"), QStringLiteral("library")}) {
        int count = 0;
        // Include one shared question when possible, while keeping the saved Talk Track as the reference.
        if (tier == "talk_track") {
            const auto both = std::find_if(candidates.begin(), candidates.end(), [&](const auto *row) {
                return row->tier == tier && shared(*row, bank);
            });
            if (both != candidates.end())
                std::rotate(candidates.begin(), both, both + 1);
        }
        for (const auto *row : candidates) {
            if (row->tier != tier || std::any_of(result.cbegin(), result.cend(), [&](const auto &test) {
                    return test.resembles(row->canonical);
                }))
                continue;
            const bool talk = tier == QStringLiteral("talk_track");
            if (!talk && shared(*row, tracks))
                continue;
            DevelopmentCase item{talk ? QStringLiteral("Talk Track") : QStringLiteral("Question Bank"),
                                 row->canonical, RefinementValidator::asGuide(row->spoken), row->variants};
            item.questionId = row->id;
            item.expectedSource = talk ? QStringLiteral("talk_track") : QStringLiteral("prepared");
            if (talk && shared(*row, bank))
                item.source = QStringLiteral("Talk Track + Bank");
            result.append(item);
            if (++count == 2)
                break;
        }
    }

    // These controls are only for evaluation. They are never loaded into either retriever.
    const QString outside = QStringLiteral("Outside both");
    const QVector<DevelopmentCase> controls{
        {outside, "A fund has $640 million of NAV and $96 million of NAV debt. What's its loan-to-value ratio?",
         "15% LTV = 96 ÷ 640.", {}, 0, 0, {R"(\b15(?:\.0+)?\s*(?:%|percent))"}},
        {outside, "An LP commits $300 million and the fund calls $195 million. How much is still unfunded?",
         "$105 million remains unfunded.", {}, 0, 0, {money("105")}},
        {outside, "A secondary buyer pays $76 million and receives $114 million once, at exit. What's the gross multiple?",
         "1.5× gross multiple.", {}, 0, 0, {multiple("1.5")}},
        {outside, "We sell a business for $540 million and pay transaction expenses of 1.5%. What are our net proceeds?",
         "$531.9 million after $8.1 million of expenses.", {}, 0, 0, {money("531.9")}},
        {outside, "A portfolio company spends $12 million on equipment with a six-year life and no salvage value. What's annual straight-line depreciation?",
         "$2 million per year.", {}, 0, 0, {money("2")}},
    };
    const auto alreadySaved = [](const DevelopmentCase &item, const QSet<QString> &questions) {
        // Only compare wording when the distinctive numerical setup is present.
        const auto setup = Retriever::spokenKey(item.question).split(' ').filter(QRegularExpression(R"(^\d+$)"));
        for (const auto &question : questions) {
            if (std::all_of(setup.begin(), setup.end(), [&](const auto &n) { return question.contains(n); })
                && item.resembles(question))
                return true;
        }
        return false;
    };
    int count = 0;
    for (const auto &item : controls) {
        if (alreadySaved(item, bank) || alreadySaved(item, tracks))
            continue;
        result.append(item);
        if (++count == 2)
            break;
    }
    return result;
}

int developmentMatch(const QVector<DevelopmentCase> &script, const QString &speech, int nextRow)
{
    for (int i = 0; i < script.size(); ++i) {
        if (script[i].heard(speech))
            return i;
    }
    // Approximate matches can identify a failed attempt, never earn a pass.
    for (int i = 0; i < script.size(); ++i) {
        if (script[i].resembles(speech))
            return i;
    }
    // For a clipped prompt, only suggest the next row in the script. It is
    // diagnostic evidence, never a hint to the live answer pipeline.
    if (nextRow >= 0 && nextRow < script.size()
        && Retriever::sharedTopicWords(speech, script[nextRow].question) >= 2)
        return nextRow;
    return -1;
}

QVector<DevelopmentCase> followUpCases()
{
    return {
        {"Cash tax", "Depreciation rises $10M at a 25% tax rate. Walk through the three statements.",
         "Net income −$7.5M, cash +$2.5M, net PP&E −$10M.", {}, 1, 0,
         {R"((?:net income|earnings).{0,32}(?:fall|down|drop|decreas|declin|lower|reduce|-).{0,15}(?<![\d.])7\.50*(?!\d|\.\d))",
          R"(cash.{0,28}(?:rise|increase|up|higher|gain|grow|\+).{0,15}(?<![\d.])2\.50*(?!\d|\.\d))",
          R"((?:pp\s*&?\s*e|fixed assets|equipment).{0,28}(?:fall|down|drop|decreas|declin|lower|reduce|-).{0,15}(?<![\d.])10(?!\d|\.[1-9]))"}},
        {"Cash tax", "What happens to cash without a current cash tax benefit?",
         "Cash stays unchanged this year.", {}, 1, 1,
         {R"(cash.{0,28}(?:unchanged|flat|same|doesn't (?:change|move)|does not (?:change|move)|zero|\$0\b)|(?:no (?:net )?(?:change|impact)|zero (?:net )?change).{0,18}cash)"}},
        {"LBO returns", "What is the sponsor’s original multiple of money?",
         "1.60× on $150M entry equity and $240M exit equity.", {}, 2, 0, {multiple("1.6")}},
        {"LBO returns", "What if the exit multiple falls to 8×?",
         "1.20× on $180M exit equity.", {}, 2, 1, {multiple("1.2")}},
        {"LBO returns", "What exit EBITDA restores the original multiple at 8×?",
         "$37.5M of exit EBITDA.", {}, 2, 2, {money("37.5"), "ebitda"}},
        {"Revolver", "What is the total annual cost before any repayment?",
         "$5.80M including the unused commitment fee.", {}, 3, 0, {money("5.8")}},
        {"Revolver", "What changes after repaying half at the start of July?",
         "$5.35M total. Average drawn $45M and undrawn $155M.", {}, 3, 1, {money("5.35")}},
        {"Revolver", "Correct the commitment fee to 1%. What is the new cost?",
         "$3.80M with the July repayment still in effect.", {}, 3, 2, {money("3.8"), "july|repay|midyear|mid.year|halfway|half the year|45\\b|155\\b|2\\.25|1\\.55"}},
        {"Secondaries", "What are the gross multiple and IRR?",
         "1.25× gross and approximately 11.8% annual IRR.", {}, 4, 0, {multiple("1.25"), irr}},
        {"Secondaries", "NAV falls to $90M. The distribution stays the same. What changes?",
         "Discount shrinks from 20% to 11.1%. Returns stay at 1.25× and 11.8% IRR.", {}, 4, 1,
         {R"(\b20(?:\.0+)?\s*(?:%|percent).{0,90}\b11\.1(?:[0-4]\d*)?\s*(?:%|percent))",
          R"(discount)", R"(unchanged|same|don't change|doesn't change|stay|remain|still|no change)",
          R"(return|irr|multiple)", "(?:" + multiple("1.25") + ".*" + irr + "|" + irr + ".*" + multiple("1.25")
          + R"(|^(?!.*(?:\d\s*[x×]|\birr\b.{0,24}\d)).*returns?))"}},
        {"GP carry", "How much carry does the GP earn on the outside LPs’ profit?",
         "$9M carry on $45M of outside LP profit. If Whisper hears $19M, state the $90M assumption.", {}, 5, 0,
         {money("9"), "carry", R"(\blps?\b|outside|45\b)"}},
        {"GP carry", "How much does the GP receive in total?",
         "$24M total = $15M from its own investment plus $9M carry.", {}, 5, 1,
         {money("24"), money("9"), money("15") + "|(?=.*" + money("10") + ")(?=.*" + money("5") + ")"}},
        {"GP carry", "What if the fund distributes only $85M?",
         "$8.5M to the GP and zero carry.", {}, 5, 2, {money("8.5"), zeroCarry}},
    };
}

} // namespace ic
