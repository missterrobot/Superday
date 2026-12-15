#pragma once

#include <QHash>
#include <QSqlDatabase>
#include <QString>
#include <QVariantMap>
#include <QVector>

namespace ic {

struct FactRecord {
    qint64 id = 0;
    qint64 profileId = 0;
    QString category;
    QString content;
    qint64 sourceDocumentId = 0;
    QString sourcePassage;
    double confidence = 0;
    QString verificationStatus;
    QString origin = QStringLiteral("resume");
};

struct QuestionRecord {
    qint64 id = 0;
    qint64 preparationId = 0;
    QString canonical;
    QString intent;
    QString category;
    QString tier;
    double confidence = 0;
    bool needsMoreInfo = false;
    QString spoken;
    QString detailed;
    QStringList talkingPoints;
    QStringList variants;
    bool approved = false;
    qint64 answerId = 0;
    QVector<qint64> parentIds;
};

struct TalkTrackImportResult {
    int copied = 0;
    int skipped = 0;
    QString error;
};

class Database {
public:
    explicit Database(const QString &filePath, const QString &connectionName = QString());
    ~Database();

    bool isOpen() const;
    QString errorString() const;
    QSqlDatabase sql() const;

    qint64 createProfile(const QString &name);
    bool renameProfile(qint64 id, const QString &name);
    bool updateProfile(qint64 id, const QString &name, const QString &summary);
    QVariantList profiles() const;
    bool profileExists(qint64 id) const;

    qint64 insertResume(qint64 profileId, const QString &filename, const QString &format, const QString &text,
                        const QString &limitation, const QString &storedPath, const QString &checksum,
                        const QString &parseStatus);
    qint64 resumeIdForChecksum(qint64 profileId, const QString &checksum) const;
    QVariantList resumesForProfile(qint64 profileId) const;
    QVariantMap resume(qint64 id) const;
    bool setActiveResume(qint64 profileId, qint64 resumeId);
    qint64 activeResumeId(qint64 profileId) const;
    bool renameResume(qint64 id, const QString &label);
    bool deleteResume(qint64 id);
    bool updateResumeText(qint64 id, const QString &text, const QString &limitation, const QString &parseStatus);
    bool deleteFactsForResume(qint64 resumeId);

    qint64 insertFact(const FactRecord &fact);
    bool updateFact(qint64 id, const QString &content, const QString &verificationStatus);
    QVariantList factsForProfile(qint64 profileId) const;
    QVariantList factsForContext(qint64 profileId, qint64 resumeId) const;

    qint64 insertJob(const QString &url, const QString &company, const QString &title, const QString &location,
                     const QString &seniority, const QString &notes, const QString &sourceText,
                     const QString &extractedJson);
    QVariantList jobs() const;
    QVariantMap job(qint64 id) const;
    qint64 jobIdForUrl(const QString &url) const;
    bool updateJob(qint64 id, const QString &url, const QString &company, const QString &title,
                   const QString &location, const QString &notes, const QString &sourceText,
                   const QString &extractedJson);
    bool deleteJob(qint64 id);

    QVariantMap interviewMaterials(qint64 profileId, qint64 jobId) const;
    bool saveInterviewMaterials(qint64 profileId, qint64 jobId, const QString &intro,
                                const QStringList &questions, const QString &outro);

    qint64 createPreparation(qint64 profileId, qint64 jobId, int targetLibrarySize, qint64 resumeId = 0,
                             const QString &resumeChecksum = {}, const QString &jobRevision = {});
    qint64 compatiblePreparation(qint64 profileId, qint64 resumeId, const QString &resumeChecksum,
                                 qint64 jobId) const;
    bool updatePreparationProgress(qint64 id, const QString &status, int completedBatches, int totalBatches,
                                   const QString &usageJson);
    QVariantMap preparation(qint64 id) const;
    QVariantList preparationsForProfile(qint64 profileId) const;

    qint64 upsertQuestion(const QuestionRecord &question);
    QVariantList talkTrackImportSources(qint64 profileId, qint64 resumeId, qint64 destinationJobId) const;
    TalkTrackImportResult loadTalkTrackTemplates(qint64 preparationId);
    TalkTrackImportResult importTalkTrack(qint64 sourcePreparationId, qint64 profileId, qint64 resumeId,
                                         qint64 destinationJobId);
    bool saveTalkTrack(qint64 preparationId, qint64 questionId, const QString &canonical, const QString &spoken);
    bool deleteQuestion(qint64 questionId);
    bool setAnswerApproval(qint64 answerId, bool approved);
    bool updateAnswer(qint64 answerId, const QString &spoken, const QString &detailed, const QStringList &points);
    bool updateAnswerText(qint64 answerId, const QString &spoken, const QString &detailed);
    QVector<QuestionRecord> questionsForPreparation(qint64 preparationId) const;
    bool retainQuestions(qint64 preparationId, const QVector<qint64> &keepIds);
    void replaceFollowUps(qint64 preparationId, const QVector<QPair<qint64, qint64>> &edges);
    qint64 profileIdByName(const QString &name) const;
    void storeEmbedding(qint64 questionId, const QString &model, const QVector<float> &vector);
    QHash<qint64, QVector<float>> embeddings(const QString &model) const;

    bool setPreference(const QString &key, const QString &value);
    QString preference(const QString &key, const QString &fallback = {}) const;

    qint64 startSession(qint64 preparationId, bool retainTranscript, bool development = false,
                        qint64 ownerProfile = 0, qint64 ownerJob = 0);
    bool finishSession(qint64 sessionId);
    bool saveCallNotes(qint64 sessionId, qint64 profileId, qint64 jobId, const QString &text);
    QVariantList callNotes(qint64 profileId, qint64 jobId) const;
    bool deleteCallNotes(qint64 sessionId);
    bool insertTranscriptSegment(qint64 sessionId, const QString &itemId, const QString &source,
                                 const QString &text, bool interim);
    void recordUsage(const QString &scope, const QString &model, int inputTokens, int outputTokens, double usd);
    QVariantMap usageSummary() const;
    bool deleteProfile(qint64 profileId);

    static QString defaultPath();

private:
    bool migrate();
    int schemaVersion() const;
    bool columnExists(const QString &table, const QString &column) const;
    void repairImportedProfileNames();
    QString connectionName_;
    QString filePath_;
    QString error_;
};

}  // namespace ic
