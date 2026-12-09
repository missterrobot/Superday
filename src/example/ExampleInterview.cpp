#include "example/ExampleInterview.h"

#include <QDir>
#include <QFile>

namespace ic {
namespace {

QuestionRecord makeQuestion(const QString &code, const QString &canonical, const QString &spoken,
                            const QStringList &points, const QStringList &variants)
{
    QuestionRecord record;
    record.category = code;
    record.canonical = canonical;
    record.intent = code;
    record.tier = QStringLiteral("talk_track");
    record.spoken = spoken;
    record.detailed = spoken;
    record.talkingPoints = points;
    record.variants = variants;
    record.approved = true;
    record.confidence = 0.9;
    return record;
}

const QString kName = QStringLiteral("Alex Morgan — Example Candidate");

}  // namespace

QVector<QuestionRecord> exampleQuestions()
{
    return {
        makeQuestion(QStringLiteral("Q01"),
                     QStringLiteral("Walk me through your resume and how you got to where you are today."),
                     QStringLiteral("I am a second-year investment banking analyst, and the thread through my work is learning how a transaction is actually put together. I have spent most of my time on GP-led secondary processes, including single-asset continuation vehicles. That work put me close to valuation, operating models, investor materials, and the coordination of due diligence. I like the craft of getting the numbers to tell a consistent story, and I want the next step to be on the investing side, where I underwrite a business rather than only advise on a process. This is a synthetic example profile, not a real person."),
                     {QStringLiteral("Investment banking background"), QStringLiteral("GP-led secondaries"),
                      QStringLiteral("Financial modeling"), QStringLiteral("Transaction execution"),
                      QStringLiteral("Transition to investing")},
                     {QStringLiteral("Tell me about yourself and your background."),
                      QStringLiteral("How did you get to where you are today?")}),
        makeQuestion(QStringLiteral("Q02"),
                     QStringLiteral("Why do you want to transition from investment banking into private equity?"),
                     QStringLiteral("Banking has taught me how to run a process, but the judgment I want to develop is whether a business is worth owning. In private equity I would move from advising on a transaction to underwriting an investment thesis, testing the risks, and staying with the company after closing. I am drawn to the long-term ownership problem: what has to be true for the business to compound, and what would break the case. Diligence, both commercial and financial, is the part of the job I want to be accountable for. This example is fictional."),
                     {QStringLiteral("Advisory to principal investing"), QStringLiteral("Investment judgment"),
                      QStringLiteral("Long-term ownership"), QStringLiteral("Commercial and financial diligence"),
                      QStringLiteral("Value creation")},
                     {QStringLiteral("Why private equity instead of staying in banking?"),
                      QStringLiteral("Why do you want to leave investment banking?")}),
        makeQuestion(QStringLiteral("Q03"),
                     QStringLiteral("Walk me through the most interesting transaction you've worked on. What was the investment thesis?"),
                     QStringLiteral("The fictional transaction I use for this example is a sponsor-backed business services company moving into a single-asset continuation vehicle. The illustrative enterprise value is $250 million. On $25 million of EBITDA, that is a 10.0x entry multiple. Illustrative net debt is $75 million, so the implied equity value is $175 million. The sponsor's rationale was to keep owning a business it already knew, rather than sell it, and to keep investing behind the same platform. My role in the example was the model, the valuation bridge, the investor materials, and the sensitivities. These figures are invented for the demonstration and are not a real deal."),
                     {QStringLiteral("Single-asset continuation vehicle"), QStringLiteral("Business services platform"),
                      QStringLiteral("$250 million enterprise value"), QStringLiteral("10.0x EBITDA entry multiple"),
                      QStringLiteral("Continued ownership and value creation")},
                     {QStringLiteral("Tell me about a deal you worked on."),
                      QStringLiteral("What was the investment thesis on your transaction?")}),
        makeQuestion(QStringLiteral("Q04"),
                     QStringLiteral("What was your specific responsibility on that transaction, and what was the most challenging part of your involvement?"),
                     QStringLiteral("On that same fictional continuation vehicle, I owned the operating model, the valuation, the sensitivity cases, and the pages that went into the investor materials. The hard part was keeping the assumptions consistent. A growth case that looked fine in the forecast would break the returns if the exit multiple or the margin did not move with it. I spent the time reconciling those cases so the story in the book matched the model. I did not invent a different transaction or a different set of numbers. This is still the $250 million business-services example."),
                     {QStringLiteral("Financial modeling"), QStringLiteral("Valuation analysis"),
                      QStringLiteral("Sensitivity analysis"), QStringLiteral("Investor materials"),
                      QStringLiteral("Consistency of assumptions")},
                     {QStringLiteral("What did you personally do on that deal?"),
                      QStringLiteral("What was the hardest part of your work on that transaction?")}),
        makeQuestion(QStringLiteral("Q05"),
                     QStringLiteral("Can you walk me through the mechanics of a leveraged buyout, from the initial purchase price through the eventual exit?"),
                     QStringLiteral("You start with entry enterprise value, the price for the business. Sources and uses show how debt and equity fund that price and the fees. The operating forecast produces cash flow, and the debt schedule shows interest and paydown. At exit you value the business again, subtract remaining net debt, and the equity value that is left is what the sponsor owns. MOIC and IRR describe that equity outcome against the cash invested. The mechanics only matter if the operating case is one you believe."),
                     {QStringLiteral("Entry valuation"), QStringLiteral("Sources and uses"),
                      QStringLiteral("Operating forecast"), QStringLiteral("Debt schedule"),
                      QStringLiteral("Exit valuation"), QStringLiteral("Equity returns")},
                     {QStringLiteral("Walk me through an LBO."),
                      QStringLiteral("How does a leveraged buyout work from purchase to exit?")}),
        makeQuestion(QStringLiteral("Q06"),
                     QStringLiteral("What are the three primary drivers of returns in a leveraged buyout, and how would you evaluate their relative importance?"),
                     QStringLiteral("The three drivers are EBITDA growth, net debt reduction from cash flow, and a change in the valuation multiple. Growth and debt paydown are closer to what the company and the owner can influence. Multiple expansion is real when it happens, but it is the least reliable thing to underwrite, because it depends on the exit market. I would rather see a thesis that still works if the multiple is flat or down. Expansion can be upside. It should not be the plan."),
                     {QStringLiteral("EBITDA growth"), QStringLiteral("Debt repayment"),
                      QStringLiteral("Multiple expansion"), QStringLiteral("Operational value creation"),
                      QStringLiteral("Downside sensitivities")},
                     {QStringLiteral("Can you explain what generates returns in an LBO?"),
                      QStringLiteral("What drives equity returns in a buyout?")}),
        makeQuestion(QStringLiteral("Q07"),
                     QStringLiteral("How would you determine how much debt a business can support, and what factors would influence your decision?"),
                     QStringLiteral("I would start with sustainable free cash flow, not a single leverage multiple. Quality of EBITDA, interest coverage, cash conversion, the capital spending the business cannot skip, cyclicality, liquidity, covenants, and the maturity wall all change how much debt is sensible. Then I would stress the case. If a downside year breaks coverage or forces a refinancing at a bad time, the opening leverage was too high. A turn of EBITDA is a reference point, not the decision."),
                     {QStringLiteral("Sustainable cash flow"), QStringLiteral("Leverage ratios"),
                      QStringLiteral("Interest coverage"), QStringLiteral("Liquidity and covenants"),
                      QStringLiteral("Downside stress testing")},
                     {QStringLiteral("How would you decide how much leverage to use?"),
                      QStringLiteral("How much debt can this business support?")}),
        makeQuestion(QStringLiteral("Q08"),
                     QStringLiteral("If two companies have identical EBITDA but trade at different valuation multiples, what factors might explain the difference?"),
                     QStringLiteral("The same EBITDA can hide very different businesses. Growth, the durability of the margin, how much cash actually drops out, recurring revenue versus project revenue, customer concentration, a real competitive advantage, and how much capital the model needs all change what a buyer should pay. Risk and what the market already expects matter too. I would not treat the multiple gap as a rounding error. I would ask which of those differences is structural."),
                     {QStringLiteral("Growth expectations"), QStringLiteral("Revenue quality"),
                      QStringLiteral("Cash conversion"), QStringLiteral("Competitive positioning"),
                      QStringLiteral("Capital intensity"), QStringLiteral("Risk profile")},
                     {QStringLiteral("Why would two companies with the same earnings be valued differently?"),
                      QStringLiteral("Why do identical EBITDA figures deserve different multiples?")}),
        makeQuestion(QStringLiteral("Q09"),
                     QStringLiteral("Given your experience with GP-led continuation vehicles, what are the primary conflicts of interest in a continuation vehicle transaction, and how can they be mitigated?"),
                     QStringLiteral("The sponsor is involved on both sides. It is selling an asset it manages and buying it again in a new vehicle, so valuation, the crystallization of carry, and the fee stream can all pull in a direction that is better for the GP than for every LP. Information is uneven. Mitigants include a real price-discovery process, clear disclosure, LPAC involvement, independent advice or a fairness review where it is warranted, and a meaningful election for LPs. None of those, by itself, makes the conflict disappear."),
                     {QStringLiteral("GP involvement on both sides"), QStringLiteral("Valuation incentives"),
                      QStringLiteral("Carry and fee economics"), QStringLiteral("LP election rights"),
                      QStringLiteral("Competitive price discovery"), QStringLiteral("Independent review and disclosure")},
                     {QStringLiteral("What conflicts come up in a continuation vehicle?"),
                      QStringLiteral("How do you mitigate GP conflicts on a GP-led deal?")}),
        makeQuestion(QStringLiteral("Q10"),
                     QStringLiteral("Imagine a portfolio company is significantly underperforming its original investment case. How would you approach evaluating the situation and deciding what to do next?"),
                     QStringLiteral("I would put the actual results next to the original thesis and see which assumptions failed. Then I would separate a temporary miss from a structural problem, and I would look at liquidity, covenant headroom, and whether management is executing the plan that was underwritten. From there the choices are an operating fix, a revised forecast, or a strategic alternative. I would not jump to a new story until I can say what changed and what is still true."),
                     {QStringLiteral("Actual versus investment case"), QStringLiteral("Root-cause analysis"),
                      QStringLiteral("Liquidity and leverage"), QStringLiteral("Management execution"),
                      QStringLiteral("Corrective action"), QStringLiteral("Revised investment outlook")},
                     {QStringLiteral("A portfolio company is missing its plan. What do you do?"),
                      QStringLiteral("How would you handle an underperforming investment?")}),
    };
}

ExampleLoad loadExampleInterview(Database &database, const QString &storageDirectory)
{
    ExampleLoad result;
    qint64 profileId = database.profileIdByName(kName);
    result.created = profileId == 0;
    if (profileId == 0) {
        profileId = database.createProfile(kName);
        if (profileId == 0) {
            result.message = database.errorString();
            return result;
        }
    }
    result.profileId = profileId;
    const QString resumeText = QStringLiteral(
        "Alex Morgan — Example Candidate\n"
        "This resume is synthetic demonstration data.\n\n"
        "Experience\n"
        "Investment Banking Analyst, fictional coverage group\n"
        "Second-year analyst focused on GP-led secondary transactions and single-asset continuation vehicles.\n"
        "Built operating models, valuation analyses, investor presentation materials, and sensitivity cases.\n\n"
        "Selected example transaction\n"
        "Sponsor-backed business services company. Single-asset continuation vehicle.\n"
        "Illustrative enterprise value $250 million. Illustrative EBITDA $25 million. Entry multiple 10.0x.\n"
        "Illustrative net debt $75 million. Implied equity value $175 million.\n"
        "Responsibilities: financial modeling, valuation, investor materials, and sensitivity analysis.\n\n"
        "Interest\n"
        "Transition from investment banking into a private equity investing role.\n");
    qint64 resumeId = database.activeResumeId(profileId);
    if (resumeId == 0) {
        QDir().mkpath(storageDirectory);
        const QString path = storageDirectory + QStringLiteral("/alex-morgan-example.txt");
        QFile file(path);
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            file.write(resumeText.toUtf8());
            file.close();
        }
        resumeId = database.insertResume(profileId, QStringLiteral("Alex_Morgan_Example.txt"), QStringLiteral("txt"),
                                         resumeText, QStringLiteral("Synthetic demonstration resume."), path,
                                         QStringLiteral("example-alex-morgan"), QStringLiteral("extracted"));
        FactRecord fact;
        fact.profileId = profileId;
        fact.sourceDocumentId = resumeId;
        fact.category = QStringLiteral("synthetic");
        fact.content = QStringLiteral("Synthetic demonstration candidate. The continuation-vehicle figures are fictional.");
        fact.verificationStatus = QStringLiteral("synthetic");
        fact.origin = QStringLiteral("resume");
        fact.confidence = 1;
        database.insertFact(fact);
    }
    result.resumeId = resumeId == 0 ? database.activeResumeId(profileId) : resumeId;
    const QString jobText = QStringLiteral(
        "Company: Northwind Capital (fictional)\n"
        "Position: Private Equity Associate\n"
        "Location: New York\n\n"
        "Northwind Capital is a fictional firm used only for this demonstration.\n\n"
        "Responsibilities\n"
        "- Evaluate investment opportunities.\n"
        "- Build LBO and operating models.\n"
        "- Conduct financial and commercial due diligence.\n"
        "- Assess downside risks.\n"
        "- Prepare investment committee materials.\n"
        "- Support portfolio company monitoring.\n");
    qint64 jobId = 0;
    for (const auto &job : database.jobs()) {
        const auto map = job.toMap();
        if (map.value(QStringLiteral("company")).toString() == QStringLiteral("Northwind Capital (fictional)"))
            jobId = map.value(QStringLiteral("id")).toLongLong();
    }
    if (jobId == 0) {
        jobId = database.insertJob(QString(), QStringLiteral("Northwind Capital (fictional)"),
                                   QStringLiteral("Private Equity Associate"), QStringLiteral("New York"),
                                   QStringLiteral("Associate"), QStringLiteral("Synthetic demonstration job."), jobText,
                                   QStringLiteral("{}"));
    }
    result.jobId = jobId;
    const auto resume = database.resume(result.resumeId);
    qint64 preparationId = database.compatiblePreparation(profileId, result.resumeId,
                                                         resume.value(QStringLiteral("checksum")).toString(), jobId);
    if (preparationId == 0) {
        preparationId = database.createPreparation(profileId, jobId, 10, result.resumeId,
                                                   resume.value(QStringLiteral("checksum")).toString(),
                                                   database.job(jobId).value(QStringLiteral("updatedAt")).toString());
        QHash<QString, qint64> ids;
        for (auto question : exampleQuestions()) {
            question.preparationId = preparationId;
            const qint64 id = database.upsertQuestion(question);
            ids.insert(question.category, id);
        }
        if (ids.contains(QStringLiteral("Q03")) && ids.contains(QStringLiteral("Q04")))
            database.replaceFollowUps(preparationId, {{ids.value(QStringLiteral("Q03")), ids.value(QStringLiteral("Q04"))}});
        database.updatePreparationProgress(preparationId, QStringLiteral("ready"), 1, 1, QStringLiteral("{}"));
    }
    result.preparationId = preparationId;
    result.ok = profileId > 0 && result.resumeId > 0 && jobId > 0 && preparationId > 0;
    result.message = result.ok ? QStringLiteral("Example interview loaded. It does not call an AI provider.")
                               : database.errorString();
    return result;
}

}  // namespace ic
