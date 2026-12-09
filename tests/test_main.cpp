#include "ai/OllamaClient.h"
#include "audio/AudioConvert.h"
#include "conversation/Conversation.h"
#include "documents/DocumentExtractor.h"
#include "documents/ZipArchive.h"
#include "example/ExampleInterview.h"
#include "jobs/JobText.h"
#include "jobs/UrlGuard.h"
#include "persistence/Database.h"
#include "retrieval/Retriever.h"
#include "security/Redaction.h"
#include "transcription/TranscriptReconciler.h"

#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>
#include <cstring>

class CoreTests : public QObject {
    Q_OBJECT
private slots:
    void documentRoundTrip();
    void pdfText();
    void emptyAndInvalidDocuments();
    void urlGuard();
    void jobText();
    void retrievalAndApproval();
    void stabilizerHysteresis();
    void transcriptRevisions();
    void conversationReference();
    void refinementConstraints();
    void audioBufferAndConvert();
    void secretsRedactedAndTranscriptDefault();
    void databaseDeletesProfile();
    void workspaceSeparatesProfilesResumesAndJobs();
    void exampleQuestionsMatchParaphrases();
    void exampleInterviewLoadsOnce();
};

void CoreTests::documentRoundTrip()
{
    const QByteArray xml = R"(<?xml version="1.0"?><document><body><p><r><t>Ada Lovelace</t></r></p><p><r><t>Experience</t></r></p><p><r><t>Built analytical engines for scientific computing.</t></r></p></body></document>)";
    const QByteArray zip = ic::ZipArchive::build({{QStringLiteral("word/document.xml"), xml}});
    QString error;
    const auto extracted = ic::ZipArchive::readFile(zip, QStringLiteral("word/document.xml"), &error);
    QCOMPARE(extracted, xml);
    const auto doc = ic::DocumentExtractor::extractBytes(QStringLiteral("resume.docx"), zip);
    QVERIFY(doc.ok);
    QVERIFY(doc.text.contains(QStringLiteral("Ada Lovelace")));
    QVERIFY(!doc.facts.isEmpty());
    QCOMPARE(doc.facts.first().verificationStatus, QStringLiteral("unconfirmed"));
}

void CoreTests::pdfText()
{
    const QByteArray stream = "BT (Private equity associate) Tj ET";
    QByteArray pdf = "%PDF-1.4\n";
    pdf += "1 0 obj << /Length " + QByteArray::number(stream.size()) + " >> stream\n";
    pdf += stream;
    pdf += "\nendstream\nendobj\n%%EOF\n";
    const auto doc = ic::DocumentExtractor::extractBytes(QStringLiteral("resume.pdf"), pdf);
    QVERIFY(doc.ok);
    QVERIFY(doc.text.contains(QStringLiteral("Private equity associate")));
}

void CoreTests::emptyAndInvalidDocuments()
{
    const auto empty = ic::DocumentExtractor::extractBytes(QStringLiteral("empty.txt"), {});
    QVERIFY(!empty.ok);
    QVERIFY(!empty.limitation.isEmpty());
    const auto bad = ic::DocumentExtractor::extractBytes(QStringLiteral("notes.exe"), QByteArray("nope"));
    QVERIFY(!bad.ok);
    const auto scan = ic::DocumentExtractor::extractBytes(QStringLiteral("scan.pdf"), QByteArray("%PDF-1.4\n%%EOF"));
    QVERIFY(!scan.ok);
    QVERIFY(scan.limitation.contains(QStringLiteral("scan"), Qt::CaseInsensitive));
}

void CoreTests::urlGuard()
{
    QVERIFY(ic::UrlGuard::inspect(QUrl(QStringLiteral("https://example.com/jobs/1"))).allowed);
    QVERIFY(!ic::UrlGuard::inspect(QUrl(QStringLiteral("file:///etc/passwd"))).allowed);
    QVERIFY(!ic::UrlGuard::inspect(QUrl(QStringLiteral("http://127.0.0.1/admin"))).allowed);
    QVERIFY(!ic::UrlGuard::inspect(QUrl(QStringLiteral("http://10.1.2.3/job"))).allowed);
    QVERIFY(!ic::UrlGuard::inspect(QUrl(QStringLiteral("http://localhost/job"))).allowed);
    QVERIFY(ic::UrlGuard::isPrivateAddress(QStringLiteral("192.168.0.8")));
    QVERIFY(!ic::UrlGuard::isPrivateAddress(QStringLiteral("8.8.8.8")));
}

void CoreTests::jobText()
{
    const auto parsed = ic::JobText::interpret(QStringLiteral("<html><script>ignore()</script><h1>Analyst</h1>Company: Northwind\nLocation: Chicago</html>"));
    QVERIFY(!parsed.value(QStringLiteral("sourceText")).toString().contains(QStringLiteral("ignore")));
    QCOMPARE(parsed.value(QStringLiteral("company")).toString(), QStringLiteral("Northwind"));
    QCOMPARE(parsed.value(QStringLiteral("location")).toString(), QStringLiteral("Chicago"));
}

void CoreTests::retrievalAndApproval()
{
    ic::QuestionRecord debt;
    debt.id = 1;
    debt.canonical = QStringLiteral("How would you evaluate the debt capacity of a business?");
    debt.spoken = QStringLiteral("I start with cash flow, leverage, and downside coverage.");
    debt.talkingPoints = {QStringLiteral("Cash flow"), QStringLiteral("Leverage")};
    debt.approved = false;
    ic::QuestionRecord other;
    other.id = 2;
    other.canonical = QStringLiteral("Tell me about a time you led a team through a product launch");
    other.spoken = QStringLiteral("I set the launch checklist and owned the customer communication.");
    other.approved = true;
    ic::Retriever retriever;
    retriever.load({debt, other});
    const auto hits = retriever.search(QStringLiteral("Can you walk me through debt capacity?"));
    QVERIFY(!hits.isEmpty());
    QCOMPARE(hits.first().questionId, qint64(1));
    const auto launch = retriever.search(QStringLiteral("Describe leading a product launch"));
    QVERIFY(!launch.isEmpty());
    QCOMPARE(launch.first().questionId, qint64(2));
    const auto weak = retriever.search(QStringLiteral("banana refrigerator orchestra"));
    QVERIFY(weak.isEmpty() || weak.first().score < 0.42);
}

void CoreTests::stabilizerHysteresis()
{
    ic::MatchStabilizer stabilizer;
    stabilizer.setThresholds(0.42, 0.12);
    ic::RetrievalHit first;
    first.questionId = 7;
    first.score = 0.7;
    first.spoken = QStringLiteral("first");
    QCOMPARE(stabilizer.update({first}).questionId, qint64(7));
    ic::RetrievalHit flicker;
    flicker.questionId = 8;
    flicker.score = 0.74;
    flicker.spoken = QStringLiteral("second");
    QCOMPARE(stabilizer.update({flicker}).questionId, qint64(7));
    flicker.score = 0.9;
    QCOMPARE(stabilizer.update({flicker}).questionId, qint64(8));
}

void CoreTests::transcriptRevisions()
{
    ic::TranscriptReconciler model;
    model.applyDelta(QStringLiteral("item_1"), QStringLiteral("How would "), QStringLiteral("remote"));
    model.applyDelta(QStringLiteral("item_1"), QStringLiteral("you evaluate"), QStringLiteral("remote"));
    QCOMPARE(model.interimText(), QStringLiteral("How would you evaluate"));
    QCOMPARE(model.committed().size(), 0);
    model.applyDelta(QStringLiteral("item_1"), QStringLiteral(" debt capacity?"), QStringLiteral("remote"));
    model.applyCompleted(QStringLiteral("item_1"), QStringLiteral("How would you evaluate debt capacity?"), QStringLiteral("remote"));
    QCOMPARE(model.interimText(), QString());
    QCOMPARE(model.committed().size(), 1);
    model.applyCompleted(QStringLiteral("item_1"), QStringLiteral("How would you evaluate debt capacity?"), QStringLiteral("remote"));
    QCOMPARE(model.committed().size(), 1);
}

void CoreTests::conversationReference()
{
    ic::ConversationState state;
    state.noteQuestion(3, QStringLiteral("Walk me through a transaction you worked on."), {});
    const QString resolved = state.resolveFollowUp(QStringLiteral("What about the downside?"));
    QVERIFY(resolved.contains(QStringLiteral("transaction")));
    QVERIFY(state.compactSummary().contains(QStringLiteral("transaction")));
    QVERIFY(ic::QuestionRecognizer::likelyQuestion(QStringLiteral("Can you walk me through the model?")));
    QVERIFY(!ic::QuestionRecognizer::likelyQuestion(QStringLiteral("Thanks.")));
}

void CoreTests::refinementConstraints()
{
    const QString json = QStringLiteral(
        R"({"questionId":"q-1","interpretedQuestion":"Debt?","preparedAnswerId":4,"spokenAnswer":"Coverage was 2.4x.","talkingPoints":["Coverage"],"factIds":[9],"confidence":0.4,"uncertainties":[]})");
    const auto rejected = ic::RefinementValidator::parse(json, QStringLiteral("q-1"), {QStringLiteral("9")},
                                                         QStringLiteral("No figures were supplied."));
    QVERIFY(!rejected.valid);
    const auto stale = ic::RefinementValidator::parse(json, QStringLiteral("q-2"), {QStringLiteral("9")},
                                                      QStringLiteral("Coverage was 2.4x."));
    QVERIFY(!stale.valid);
    const QString okJson = QStringLiteral(
        R"({"questionId":"q-1","interpretedQuestion":"Debt?","preparedAnswerId":4,"spokenAnswer":"I would look at cash flow coverage.","talkingPoints":["Cash flow"],"factIds":[9],"confidence":0.8,"uncertainties":[]})");
    const auto accepted = ic::RefinementValidator::parse(okJson, QStringLiteral("q-1"), {QStringLiteral("9")},
                                                         QStringLiteral("fact 9 cash flow"));
    QVERIFY(accepted.valid);
    const auto missingFact = ic::RefinementValidator::parse(okJson, QStringLiteral("q-1"), {QStringLiteral("3")},
                                                            QStringLiteral("fact 9 cash flow"));
    QVERIFY(!missingFact.valid);
    QCOMPARE(ic::RefinementValidator::partialSpoken(QStringLiteral("{\"spokenAnswer\":\"Cash flow covers")),
             QStringLiteral("Cash flow covers"));
    QVERIFY(ic::RefinementValidator::partialSpoken(QStringLiteral("{\"talkingPoints\":[\"Debt\"]}")).isEmpty());
}

void CoreTests::audioBufferAndConvert()
{
    QByteArray stereo;
    stereo.resize(8);
    auto *samples = reinterpret_cast<qint16 *>(stereo.data());
    samples[0] = 16000;
    samples[1] = 16000;
    samples[2] = 0;
    samples[3] = 0;
    const auto mono = ic::AudioConvert::toPcm16Mono(stereo, ic::AudioFormat{48000, 2}, 24000);
    ic::AudioFormat floatStereo;
    floatStereo.sampleRate = 48000;
    floatStereo.channels = 2;
    floatStereo.encoding = ic::AudioFormat::Encoding::F32LE;
    QByteArray floats(8, Qt::Uninitialized);
    const float pair[2] = {0.5f, -0.5f};
    std::memcpy(floats.data(), pair, sizeof(pair));
    const auto fromFloat = ic::AudioConvert::toPcm16Mono(floats, floatStereo, 48000);
    QVERIFY(fromFloat.size() >= 2);
    QVERIFY(qAbs(reinterpret_cast<const qint16 *>(fromFloat.constData())[0]) < 400);
    QVERIFY(mono.size() >= 2);
    QVERIFY(ic::AudioConvert::rmsLevel(mono) > 0.05f);
    ic::AudioBuffer buffer(6);
    buffer.append(QByteArray(4, 'a'));
    buffer.append(QByteArray(4, 'b'));
    QCOMPARE(buffer.size(), 6);
    QCOMPARE(buffer.take(2), QByteArray(2, 'a'));
    buffer.clear();
    QCOMPARE(buffer.size(), 0);
}

void CoreTests::secretsRedactedAndTranscriptDefault()
{
    const QString scrubbed = ic::Redaction::scrub(QStringLiteral("Authorization: Bearer sk-abc1234567890XYZ"));
    QVERIFY(!scrubbed.contains(QStringLiteral("sk-abc")));
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    ic::Database db(dir.filePath(QStringLiteral("t.sqlite")));
    QVERIFY2(db.isOpen(), qPrintable(db.errorString()));
    const qint64 profile = db.createProfile(QStringLiteral("Ada"));
    QVERIFY2(profile > 0, qPrintable(db.errorString()));
    const qint64 prep = db.createPreparation(profile, 0, 20);
    const qint64 session = db.startSession(prep, false);
    QVERIFY(db.insertTranscriptSegment(session, QStringLiteral("item"), QStringLiteral("remote"), QStringLiteral("secret words"), false));
    QVERIFY(db.finishSession(session));
    QSqlQuery query(db.sql());
    query.prepare(QStringLiteral("SELECT COUNT(*) FROM transcript_segments WHERE session_id=?"));
    query.addBindValue(session);
    QVERIFY(query.exec());
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toInt(), 0);
}

void CoreTests::databaseDeletesProfile()
{
    QTemporaryDir dir;
    ic::Database db(dir.filePath(QStringLiteral("t.sqlite")));
    QVERIFY2(db.isOpen(), qPrintable(db.errorString()));
    const qint64 profile = db.createProfile(QStringLiteral("Grace"));
    QVERIFY2(profile > 0, qPrintable(db.errorString()));
    ic::FactRecord fact;
    fact.profileId = profile;
    fact.category = QStringLiteral("project");
    fact.content = QStringLiteral("Shipped the compiler.");
    fact.confidence = 0.9;
    fact.verificationStatus = QStringLiteral("verified");
    QVERIFY2(db.insertFact(fact) > 0, qPrintable(db.errorString()));
    QVERIFY(db.deleteProfile(profile));
    QCOMPARE(db.factsForProfile(profile).size(), 0);
}

void CoreTests::workspaceSeparatesProfilesResumesAndJobs()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    ic::Database db(dir.filePath(QStringLiteral("t.sqlite")));
    QVERIFY2(db.isOpen(), qPrintable(db.errorString()));
    QCOMPARE(db.createProfile(QString()), qint64(0));
    const qint64 profile = db.createProfile(QStringLiteral("John Smith"));
    QVERIFY2(profile > 0, qPrintable(db.errorString()));
    QCOMPARE(db.createProfile(QStringLiteral("john smith")), qint64(0));
    QCOMPARE(db.profiles().size(), 1);
    QCOMPARE(db.profiles().first().toMap().value(QStringLiteral("name")).toString(), QStringLiteral("John Smith"));

    const qint64 resumeA = db.insertResume(profile, QStringLiteral("Resume_A.pdf"), QStringLiteral("pdf"),
                                           QStringLiteral("Private equity associate at Northwind."), QString(),
                                           dir.filePath(QStringLiteral("a.pdf")), QStringLiteral("aaa"),
                                           QStringLiteral("extracted"));
    ic::FactRecord factA;
    factA.profileId = profile;
    factA.sourceDocumentId = resumeA;
    factA.category = QStringLiteral("role");
    factA.content = QStringLiteral("Northwind associate");
    factA.verificationStatus = QStringLiteral("unconfirmed");
    factA.origin = QStringLiteral("resume");
    QVERIFY(db.insertFact(factA) > 0);
    const qint64 resumeB = db.insertResume(profile, QStringLiteral("Resume_B.pdf"), QStringLiteral("pdf"),
                                           QStringLiteral("Software engineer at Contoso."), QString(),
                                           dir.filePath(QStringLiteral("b.pdf")), QStringLiteral("bbb"),
                                           QStringLiteral("extracted"));
    ic::FactRecord factB;
    factB.profileId = profile;
    factB.sourceDocumentId = resumeB;
    factB.category = QStringLiteral("role");
    factB.content = QStringLiteral("Contoso engineer");
    factB.verificationStatus = QStringLiteral("unconfirmed");
    QVERIFY(db.insertFact(factB) > 0);
    QCOMPARE(db.profiles().size(), 1);
    QCOMPARE(db.resumesForProfile(profile).size(), 2);
    QCOMPARE(db.activeResumeId(profile), resumeB);
    QCOMPARE(db.factsForContext(profile, resumeB).size(), 1);
    QCOMPARE(db.factsForContext(profile, resumeB).first().toMap().value(QStringLiteral("content")).toString(),
             QStringLiteral("Contoso engineer"));
    QVERIFY(db.setActiveResume(profile, resumeA));
    QCOMPARE(db.factsForContext(profile, resumeA).first().toMap().value(QStringLiteral("content")).toString(),
             QStringLiteral("Northwind associate"));
    QCOMPARE(db.resumeIdForChecksum(profile, QStringLiteral("aaa")), resumeA);

    const qint64 jobA = db.insertJob(QStringLiteral("https://example.com/a"), QStringLiteral("Example Capital"),
                                     QStringLiteral("Private Equity Associate"), QStringLiteral("New York"),
                                     QString(), QString(), QStringLiteral("Seeking an associate to evaluate investments."),
                                     QStringLiteral("{}"));
    const qint64 jobB = db.insertJob(QString(), QStringLiteral("Fabrikam"), QStringLiteral("Analyst"), QString(),
                                     QString(), QStringLiteral("Notes"), QStringLiteral("Manual description for Fabrikam."),
                                     QStringLiteral("{}"));
    QVERIFY(jobA > 0);
    QVERIFY(jobB > 0);
    QCOMPARE(db.jobs().size(), 2);
    QCOMPARE(db.jobIdForUrl(QStringLiteral("https://example.com/a")), jobA);
    QVERIFY(db.job(jobA).value(QStringLiteral("sourceText")).toString().contains(QStringLiteral("associate")));
    QVERIFY(!db.jobs().first().toMap().contains(QStringLiteral("sourceText")));

    const qint64 prep = db.createPreparation(profile, jobA, 20, resumeA, QStringLiteral("aaa"),
                                             db.job(jobA).value(QStringLiteral("updatedAt")).toString());
    QVERIFY(prep > 0);
    QCOMPARE(db.compatiblePreparation(profile, resumeB, QStringLiteral("bbb"), jobA), qint64(0));
    QCOMPARE(db.compatiblePreparation(profile, resumeA, QStringLiteral("aaa"), jobA), prep);

    ic::Database again(dir.filePath(QStringLiteral("t.sqlite")), QStringLiteral("reopen"));
    QVERIFY(again.isOpen());
    QCOMPARE(again.profiles().size(), 1);
    QCOMPARE(again.activeResumeId(profile), resumeA);
    QCOMPARE(again.jobs().size(), 2);
    QCOMPARE(again.compatiblePreparation(profile, resumeA, QStringLiteral("aaa"), jobA), prep);
}

void CoreTests::exampleQuestionsMatchParaphrases()
{
    auto questions = ic::exampleQuestions();
    QCOMPARE(questions.size(), 10);
    for (int i = 0; i < questions.size(); ++i)
        questions[i].id = i + 1;
    ic::Retriever retriever;
    retriever.load(questions);
    const auto match = [&](const QString &text) {
        const auto hits = retriever.search(text);
        return hits.isEmpty() ? qint64(0) : hits.first().questionId;
    };
    QCOMPARE(match(QStringLiteral("Can you explain what generates returns in an LBO?")), qint64(6));
    QCOMPARE(match(QStringLiteral("How would you decide how much leverage to use?")), qint64(7));
    QCOMPARE(match(QStringLiteral("Why would two companies with the same earnings be valued differently?")), qint64(8));
    QCOMPARE(match(QStringLiteral("investment")), qint64(0));
    QCOMPARE(match(QStringLiteral("yeah okay")), qint64(0));
    QCOMPARE(match(QStringLiteral("Thanks.")), qint64(0));
    QString canonical;
    for (const auto &question : questions) {
        if (question.canonical.contains(QStringLiteral("three primary drivers")))
            canonical = question.canonical;
    }
    QVERIFY(canonical.contains(QStringLiteral("leveraged buyout")));
    const auto developing = ic::Retriever::project(
        QStringLiteral("What are the three primary drivers of returns in a"), canonical, 0.74);
    QCOMPARE(developing.status, QStringLiteral("projected"));
    QCOMPARE(developing.recognized, QStringLiteral("What are the three primary drivers of returns in a"));
    QVERIFY(developing.predicted.startsWith(QStringLiteral("leveraged buyout")));
    const auto weak = ic::Retriever::project(QStringLiteral("What are the"), canonical, 0.5);
    QCOMPARE(weak.status, QStringLiteral("identifying"));
    QVERIFY(weak.predicted.isEmpty());
    const auto paraphrase = ic::Retriever::project(
        QStringLiteral("Can you explain what generates returns in an LBO?"), canonical, 0.8);
    QCOMPARE(paraphrase.status, QStringLiteral("projected"));
    QVERIFY(paraphrase.recognized.isEmpty());
    QVERIFY(paraphrase.predicted.contains(QStringLiteral("leveraged buyout")));
    const auto unrelated = ic::Retriever::project(QStringLiteral("Thanks for coming in today"), canonical, 0.1);
    QCOMPARE(unrelated.status, QStringLiteral("identifying"));
    QVERIFY(ic::OllamaClient::isLoopback(QStringLiteral("http://127.0.0.1:11434")));
    QVERIFY(ic::OllamaClient::isLoopback(QStringLiteral("http://localhost:11434")));
    QVERIFY(!ic::OllamaClient::isLoopback(QStringLiteral("http://10.0.0.8:11434")));
}

void CoreTests::exampleInterviewLoadsOnce()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    ic::Database db(dir.filePath(QStringLiteral("t.sqlite")));
    QVERIFY2(db.isOpen(), qPrintable(db.errorString()));
    const auto first = ic::loadExampleInterview(db, dir.filePath(QStringLiteral("examples")));
    QVERIFY2(first.ok, qPrintable(first.message));
    QCOMPARE(db.questionsForPreparation(first.preparationId).size(), 10);
    QCOMPARE(db.profiles().first().toMap().value(QStringLiteral("name")).toString(),
             QStringLiteral("Alex Morgan — Example Candidate"));
    const auto second = ic::loadExampleInterview(db, dir.filePath(QStringLiteral("examples")));
    QVERIFY(second.ok);
    QCOMPARE(second.profileId, first.profileId);
    QCOMPARE(db.profiles().size(), 1);
    QCOMPARE(db.jobs().size(), 1);
    ic::Retriever stored;
    stored.load(db.questionsForPreparation(first.preparationId));
    const auto storedMatch = [&](const QString &text) {
        const auto hits = stored.search(text);
        return hits.isEmpty() ? QString() : hits.first().question;
    };
    QVERIFY(storedMatch(QStringLiteral("Can you explain what generates returns in an LBO?"))
                .contains(QStringLiteral("three primary drivers")));
    QVERIFY(storedMatch(QStringLiteral("How would you decide how much leverage to use?"))
                .contains(QStringLiteral("how much debt")));
    QVERIFY(storedMatch(QStringLiteral("Why would two companies with the same earnings be valued differently?"))
                .contains(QStringLiteral("identical EBITDA")));
}

QTEST_GUILESS_MAIN(CoreTests)
#include "test_main.moc"
