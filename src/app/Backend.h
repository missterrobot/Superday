#pragma once

#include <QWindow>
#include <QQuickTextDocument>

#include <QFuture>
#include <QElapsedTimer>
#include <optional>

#include "ai/ChatGptAuth.h"
#include "ai/OllamaClient.h"
#include "ai/OpenAiClient.h"
#include "app/Development.h"
#include "app/DebriefController.h"
#include "app/CalendarController.h"
#include "app/AccountController.h"
#include "app/OpportunityTracker.h"
#include "app/QuestionBankModel.h"
#include "app/SpeechHistory.h"
#include "audio/AudioConvert.h"
#include "audio/WhisperEngine.h"
#include "conversation/Conversation.h"
#include "example/ResourceDownloads.h"
#include "persistence/Database.h"
#include "platform/common/AudioCapture.h"
#include "platform/common/FilePicker.h"
#include "retrieval/Retriever.h"
#include "transcription/LiveWhisper.h"
#include "transcription/RecoveryAudio.h"
#include "transcription/TranscriptReconciler.h"
#include "transcription/TranscriptVocabulary.h"

#include <QObject>
#include <QUrl>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>
#include <QVariantList>
#include <functional>
#include <memory>

namespace ic {

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(ic::CalendarController *calendar READ calendar CONSTANT)
    Q_PROPERTY(ic::AccountController *account READ account CONSTANT)
    Q_PROPERTY(ic::DebriefController *debrief READ debrief CONSTANT)
    Q_PROPERTY(ic::Development *development READ development CONSTANT)
    Q_PROPERTY(ic::OpportunityTracker *tracker READ tracker CONSTANT)
    Q_PROPERTY(ic::SpeechHistory *history READ history CONSTANT)
    Q_PROPERTY(QString page READ page WRITE setPage NOTIFY pageChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString statusLevel READ statusLevel NOTIFY statusChanged)
    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY dataChanged)
    Q_PROPERTY(QVariantList resumes READ resumes NOTIFY dataChanged)
    Q_PROPERTY(QVariantList facts READ facts NOTIFY dataChanged)
    Q_PROPERTY(QVariantList jobs READ jobs NOTIFY dataChanged)
    Q_PROPERTY(QVariantList talkTrackQuestions READ talkTrackQuestions NOTIFY dataChanged)
    Q_PROPERTY(ic::QuestionBankModel *questionBank READ questionBank CONSTANT)
    Q_PROPERTY(qint64 profileId READ profileId WRITE setProfileId NOTIFY dataChanged)
    Q_PROPERTY(qint64 resumeId READ resumeId NOTIFY dataChanged)
    Q_PROPERTY(qint64 jobId READ jobId WRITE setJobId NOTIFY dataChanged)
    Q_PROPERTY(qint64 preparationId READ preparationId NOTIFY dataChanged)
    Q_PROPERTY(QString profileName READ profileName NOTIFY dataChanged)
    Q_PROPERTY(QString resumeName READ resumeName NOTIFY dataChanged)
    Q_PROPERTY(QString jobTitle READ jobTitle NOTIFY dataChanged)
    Q_PROPERTY(QString jobDescription READ jobDescription NOTIFY dataChanged)
    Q_PROPERTY(QString preparationNotice READ preparationNotice NOTIFY dataChanged)
    Q_PROPERTY(QString previewKind READ previewKind NOTIFY dataChanged)
    Q_PROPERTY(QStringList previewPages READ previewPages NOTIFY dataChanged)
    Q_PROPERTY(QString extractedText READ extractedText NOTIFY dataChanged)
    Q_PROPERTY(bool canGenerate READ canGenerate NOTIFY dataChanged)
    Q_PROPERTY(bool transcriptionConfigured READ transcriptionConfigured NOTIFY settingsChanged)
    Q_PROPERTY(bool saveTranscripts READ saveTranscripts NOTIFY settingsChanged)
    Q_PROPERTY(bool localTranscriptionFallback READ localTranscriptionFallback NOTIFY settingsChanged)
    Q_PROPERTY(QVariantMap liveMaterials READ liveMaterials NOTIFY liveMaterialsChanged)
    Q_PROPERTY(QString noteSaveStatus READ noteSaveStatus NOTIFY noteSaveStatusChanged)
    Q_PROPERTY(QString preparationProvider READ preparationProvider NOTIFY settingsChanged)
    Q_PROPERTY(bool materialBusy READ materialBusy NOTIFY materialBusyChanged)
    Q_PROPERTY(bool canStartSession READ canStartSession NOTIFY dataChanged)
    Q_PROPERTY(QString chatgptStatus READ chatgptStatus NOTIFY settingsChanged)
    Q_PROPERTY(bool chatgptSignedIn READ chatgptSignedIn NOTIFY settingsChanged)
    Q_PROPERTY(bool chatgptReady READ chatgptReady NOTIFY settingsChanged)
    Q_PROPERTY(bool ollamaReachable READ ollamaReachable NOTIFY settingsChanged)
    Q_PROPERTY(bool ollamaInstalled READ ollamaInstalled NOTIFY settingsChanged)
    Q_PROPERTY(QString whisperModel READ whisperModel NOTIFY settingsChanged)
    Q_PROPERTY(bool whisperLoaded READ whisperLoaded NOTIFY settingsChanged)
    Q_PROPERTY(bool whisperLoading READ whisperLoading NOTIFY settingsChanged)
    Q_PROPERTY(QString transcriptionProvider READ transcriptionProvider NOTIFY settingsChanged)
    Q_PROPERTY(QString ollamaStatus READ ollamaStatus NOTIFY settingsChanged)
    Q_PROPERTY(QString whisperStatus READ whisperStatus NOTIFY settingsChanged)
    Q_PROPERTY(bool accelerationAvailable READ accelerationAvailable CONSTANT)
    Q_PROPERTY(bool accelerationEnabled READ accelerationEnabled WRITE setAccelerationEnabled NOTIFY settingsChanged)
    Q_PROPERTY(QString accelerationStatus READ accelerationStatus NOTIFY settingsChanged)
    Q_PROPERTY(QString retrievalMode READ retrievalMode NOTIFY settingsChanged)
    Q_PROPERTY(QString meaningStatus READ meaningStatus NOTIFY settingsChanged)
    Q_PROPERTY(double matchLexical READ matchLexical NOTIFY settingsChanged)
    Q_PROPERTY(double matchSemantic READ matchSemantic NOTIFY settingsChanged)
    Q_PROPERTY(double matchConfirm READ matchConfirm NOTIFY settingsChanged)
    Q_PROPERTY(double matchGap READ matchGap NOTIFY settingsChanged)
    Q_PROPERTY(bool wordsmithBusy READ wordsmithBusy NOTIFY wordsmithChanged)
    Q_PROPERTY(QString talkTrackDraftStage MEMBER talkTrackDraftStage_ NOTIFY talkTrackDraftBusyChanged)
    Q_PROPERTY(bool talkTrackDraftBusy READ talkTrackDraftBusy NOTIFY talkTrackDraftBusyChanged)
    Q_PROPERTY(QString verificationWarning MEMBER verificationWarning_ NOTIFY sessionChanged)
    Q_PROPERTY(int calculationCount MEMBER calculationCount_ NOTIFY sessionChanged)
    Q_PROPERTY(QString liveAnswerError READ liveAnswerError NOTIFY sessionChanged)
    Q_PROPERTY(QString wordsmithTarget READ wordsmithTarget NOTIFY wordsmithChanged)
    Q_PROPERTY(QString matchReason READ matchReason NOTIFY sessionChanged)
    Q_PROPERTY(QString retrievalTrace READ retrievalTrace NOTIFY sessionChanged)
    Q_PROPERTY(QString generationStatus READ generationStatus NOTIFY statusChanged)
    Q_PROPERTY(int audioFrameCount READ audioFrameCount NOTIFY sessionChanged)
    Q_PROPERTY(bool speechDetected READ speechDetected NOTIFY sessionChanged)
    Q_PROPERTY(QVariantList ollamaModels READ ollamaModels NOTIFY settingsChanged)
    Q_PROPERTY(QVariantList ollamaOffers READ ollamaOffers NOTIFY settingsChanged)
    Q_PROPERTY(QVariantList whisperOffers READ whisperOffers NOTIFY settingsChanged)
    Q_PROPERTY(QStringList activeModelDownloads READ activeModelDownloads NOTIFY modelDownloadsChanged)
    Q_PROPERTY(QVariantMap modelDownload READ modelDownload NOTIFY modelDownloadsChanged)
    Q_PROPERTY(QVariantList chatgptModels READ chatgptModels NOTIFY settingsChanged)
    Q_PROPERTY(QString chatgptManualModel READ chatgptManualModel NOTIFY settingsChanged)
    Q_PROPERTY(bool chatgptRefreshing READ chatgptRefreshing NOTIFY settingsChanged)
    Q_PROPERTY(bool chatgptSessionOnly READ chatgptSessionOnly NOTIFY settingsChanged)
    Q_PROPERTY(bool ollamaMatching READ ollamaMatching NOTIFY settingsChanged)
    Q_PROPERTY(bool waitingForZoom MEMBER waitingForZoom_ NOTIFY sessionChanged)
    Q_PROPERTY(QString sessionState READ sessionState NOTIFY sessionChanged)
    Q_PROPERTY(QString displayAnswerKey READ displayAnswerKey NOTIFY sessionChanged)
    Q_PROPERTY(QString previousQuestion READ previousQuestion NOTIFY sessionChanged)
    Q_PROPERTY(QString previousDisplayed READ previousDisplayed NOTIFY sessionChanged)
    Q_PROPERTY(QString liveQuestion READ liveQuestion NOTIFY sessionChanged)
    Q_PROPERTY(QString confirmedQuestion READ confirmedQuestion NOTIFY sessionChanged)
    Q_PROPERTY(bool canUndoDelete READ canUndoDelete NOTIFY undoChanged)
    Q_PROPERTY(QString preparedAnswer READ preparedAnswer NOTIFY sessionChanged)
    Q_PROPERTY(QString refinedAnswer READ refinedAnswer NOTIFY sessionChanged)
    Q_PROPERTY(QStringList talkingPoints READ talkingPoints NOTIFY sessionChanged)
    Q_PROPERTY(QString transcript READ transcript NOTIFY sessionChanged)
    Q_PROPERTY(QVariantList transcriptWords READ transcriptWords NOTIFY sessionChanged)
    Q_PROPERTY(double matchConfidence READ matchConfidence NOTIFY sessionChanged)
    Q_PROPERTY(QString recognizedQuestion READ recognizedQuestion NOTIFY sessionChanged)
    Q_PROPERTY(QString predictedQuestion READ predictedQuestion NOTIFY sessionChanged)
    Q_PROPERTY(QString questionStatus READ questionStatus NOTIFY sessionChanged)
    Q_PROPERTY(bool answerFromEarlier READ answerFromEarlier NOTIFY sessionChanged)
    Q_PROPERTY(QString answerSource READ answerSource NOTIFY sessionChanged)
    Q_PROPERTY(bool collecting READ collecting NOTIFY sessionChanged)
    Q_PROPERTY(bool checkingQuestion READ checkingQuestion NOTIFY sessionChanged)
    Q_PROPERTY(QString decisionPreview READ decisionPreview NOTIFY sessionChanged)
    Q_PROPERTY(bool transcribing READ transcribing NOTIFY sessionChanged)
    Q_PROPERTY(bool refinementEnabled READ refinementEnabled NOTIFY settingsChanged)
    Q_PROPERTY(bool liveGenerationEnabled READ liveGenerationEnabled NOTIFY settingsChanged)
    Q_PROPERTY(bool canRecoverQuestion READ canRecoverQuestion NOTIFY sessionChanged)
    Q_PROPERTY(bool recoveringQuestion READ recoveringQuestion NOTIFY sessionChanged)
    Q_PROPERTY(QString recoveryStatus READ recoveryStatus NOTIFY sessionChanged)
    Q_PROPERTY(QStringList recoveredQuestions READ recoveredQuestions NOTIFY sessionChanged)
    Q_PROPERTY(int recoveredQuestionIndex READ recoveredQuestionIndex NOTIFY sessionChanged)
    Q_PROPERTY(bool refining READ refining NOTIFY sessionChanged)
    Q_PROPERTY(float audioLevel READ audioLevel NOTIFY audioLevelChanged)
    Q_PROPERTY(QString meterStatus READ meterStatus NOTIFY meterStatusChanged)
    Q_PROPERTY(QStringList audioDevices READ audioDevices NOTIFY audioDevicesChanged)
    Q_PROPERTY(QString audioDevice READ audioDevice NOTIFY audioDevicesChanged)
    Q_PROPERTY(QString platform READ platform CONSTANT)
    Q_PROPERTY(bool overlayUsesWayland READ overlayUsesWayland CONSTANT)
    Q_PROPERTY(int overlayFrameRadius READ overlayFrameRadius CONSTANT)
    Q_PROPERTY(bool layerShellAvailable READ layerShellAvailable CONSTANT)
    Q_PROPERTY(QString apiKeyState READ apiKeyState NOTIFY settingsChanged)
    Q_PROPERTY(double estimatedSpend READ estimatedSpend NOTIFY settingsChanged)
    Q_PROPERTY(bool overlayOpen READ overlayOpen NOTIFY sessionChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY sessionChanged)
    Q_PROPERTY(bool interrupted READ interrupted NOTIFY sessionChanged)
    Q_PROPERTY(bool sessionOpen READ sessionOpen NOTIFY sessionChanged)
    Q_PROPERTY(QString examplePlayback READ examplePlayback NOTIFY sessionChanged)
    Q_PROPERTY(QString exampleRecording READ exampleRecordingPath NOTIFY resourcesChanged)
    Q_PROPERTY(ic::ResourceDownloads *downloads READ downloads CONSTANT)
    Q_PROPERTY(QVariantList resourceOffers READ resourceOffers NOTIFY resourcesChanged)
    Q_PROPERTY(QString resourceMessage READ resourceMessage NOTIFY resourcesChanged)
    Q_PROPERTY(QString liveAnswer READ liveAnswer NOTIFY sessionChanged)
    Q_PROPERTY(QString interpretedQuestion READ interpretedQuestion NOTIFY sessionChanged)
    Q_PROPERTY(QStringList questionBankPaths READ questionBankPaths NOTIFY dataChanged)
    Q_PROPERTY(int questionBankCount READ questionBankCount NOTIFY dataChanged)
    Q_PROPERTY(int workspaceQuestionCount READ workspaceQuestionCount NOTIFY dataChanged)
    Q_PROPERTY(int searchableQuestionCount READ searchableQuestionCount NOTIFY dataChanged)

public:
    Development *development() { return &development_; }
    CalendarController *calendar() { return &calendar_; }
    AccountController *account() { return &account_; }
    DebriefController *debrief() { return &debrief_; }
    SpeechHistory *history() { return history_.get(); }
    OpportunityTracker *tracker() { return &tracker_; }
    explicit Backend(QObject *parent = nullptr);
    ~Backend() override;

    QString page() const { return page_; }
    void setPage(const QString &page);
    QString status() const { return status_; }
    QString statusLevel() const { return statusLevel_; }
    QVariantList profiles() const;
    QVariantList resumes() const;
    QVariantList facts() const;
    QVariantList jobs() const;
    const QVariantList &talkTrackQuestions() const { return talkTrackQuestions_; }
    QuestionBankModel *questionBank() { return &questionBank_; }
    qint64 profileId() const { return profileId_; }
    void setProfileId(qint64 id);
    qint64 resumeId() const { return resumeId_; }
    qint64 jobId() const { return jobId_; }
    void setJobId(qint64 id);
    qint64 preparationId() const { return preparationId_; }
    QString profileName() const;
    QString resumeName() const;
    QString jobTitle() const;
    QString jobDescription() const;
    QString preparationNotice() const { return preparationNotice_; }
    QString previewKind() const { return previewKind_; }
    QStringList previewPages() const { return previewPages_; }
    QString extractedText() const { return extractedText_; }
    bool canGenerate() const;
    bool transcriptionConfigured() const;
    bool saveTranscripts() const { return preference("transcript.save", "1") != "0"; }
    bool localTranscriptionFallback() const { return localTranscriptionFallback_; }
    bool canStartSession() const;
    QString sessionState() const { return sessionState_; }
    QString previousQuestion() const { return previousQuestion_; }
    QString previousDisplayed() const { return previousDisplayed_; }
    QString liveQuestion() const { return liveQuestion_; }
    QString confirmedQuestion() const { return confirmedQuestion_; }
    bool canUndoDelete() const { return canUndoDelete_; }
    QString preparedAnswer() const { return preparedAnswer_; }
    QString refinedAnswer() const { return refinedAnswer_; }
    QStringList talkingPoints() const { return talkingPoints_; }
    QString displayAnswerKey() const { return lastUtterance_; }
    QString transcript() const { return transcript_; }
    QVariantList transcriptWords() const { return transcriptWords_; }
    double matchConfidence() const { return matchConfidence_; }
    bool refining() const { return refining_; }
    float audioLevel() const { return audioLevel_; }
    QString meterStatus() const { return meterStatus_; }
    QStringList audioDevices() const;
    QString audioDevice() const { return audioDevice_; }
    QString platform() const;
    bool layerShellAvailable() const;
    bool overlayUsesWayland() const;
    int overlayFrameRadius() const;
    QString apiKeyState() const;
    QString chatgptStatus() const { return chatgptStatus_; }
    bool chatgptSignedIn() const { return chatgpt_.account().signedIn; }
    bool ollamaReachable() const { return ollamaReachable_; }
    bool ollamaInstalled() const { return localOllama_ || ollamaReachable_; }
    bool chatgptReady() const { return chatgptSignedIn() && chatgpt_.account().inferenceAllowed; }
    QString whisperModel() const;
    bool whisperLoading() const { return modelLoading_ || modelQueued_; }
    bool whisperLoaded() const { return !whisperLoading() && whisper_.loaded() && whisper_.loadedPath() == preference("whisper.modelPath"); }
    QString transcriptionProvider() const { return transcriptionProvider_; }
    QString ollamaStatus() const { return ollamaStatus_; }
    QString whisperStatus() const { return whisperStatus_; }
    bool accelerationAvailable() const { return WhisperEngine::accelerationAvailable(); }
    bool accelerationEnabled() const;
    void setAccelerationEnabled(bool enabled);
    QString accelerationStatus() const;
    QString retrievalMode() const;
    QString meaningStatus() const { return meaningStatus_; }
    double matchLexical() const { return lexicalWeight_; }
    double matchSemantic() const { return semanticWeight_; }
    double matchConfirm() const { return confirm_; }
    double matchGap() const { return gap_; }
    bool wordsmithBusy() const { return wordsmithBusy_; }
    bool talkTrackDraftBusy() const { return talkTrackDraftBusy_; }
    QString liveAnswerError() const { return liveAnswerError_; }
    QString wordsmithTarget() const { return wordsmithTarget_; }
    QString matchReason() const { return matchReason_; }
    QString retrievalTrace() const { return retrievalTrace_; }
    QString generationStatus() const { return generationStatus_; }
    int audioFrameCount() const { return audioFrameCount_; }
    bool speechDetected() const { return speechDetected_; }
    QVariantList ollamaModels() const { return ollamaModels_; }
    QVariantList ollamaOffers() const;
    QVariantList whisperOffers() const;
    QStringList activeModelDownloads() const;
    QVariantMap modelDownload() const;
    QVariantList chatgptModels() const;
    QString chatgptManualModel() const { return preference("chatgpt.manualModel"); }
    bool chatgptRefreshing() const { return chatgptRefreshing_; }
    bool chatgptSessionOnly() const;
    bool ollamaMatching() const { return preference("ai.embeddings") == "ollama"; }
    double estimatedSpend() const;
    bool overlayOpen() const { return overlayOpen_; }
    bool paused() const { return paused_; }
    bool interrupted() const { return resumeRequired_; }
    bool sessionOpen() const { return sessionId_ != 0; }
    QString examplePlayback() const { return examplePlayback_; }
    ResourceDownloads *downloads() { return &downloads_; }
    QVariantList resourceOffers() const;
    QString resourceMessage() const { return resourceMessage_; }
    QString liveAnswer() const { return liveAnswer_; }
    QString interpretedQuestion() const { return interpretedQuestion_; }
    QStringList questionBankPaths() const;
    int questionBankCount() const { return libraryQuestionCount_; }
    int workspaceQuestionCount() const { return searchableQuestionCount() - libraryQuestionCount_; }
    int searchableQuestionCount() const { return talkRetriever_.size() + retriever_.size(); }
    QString recognizedQuestion() const { return recognizedQuestion_; }
    QString predictedQuestion() const { return predictedQuestion_; }
    QString questionStatus() const { return questionStatus_; }
    bool answerFromEarlier() const { return answerFromEarlier_; }
    QString answerSource() const { return answerSource_; }
    bool collecting() const { return collecting_; }
    bool checkingQuestion() const { return checkingQuestion_ && predictedSpeech_.isEmpty(); }
    QString decisionPreview() const { return decisionPreview_; }
    bool transcribing() const { return transcribing_; }
    bool refinementEnabled() const;
    bool liveGenerationEnabled() const;
    bool canRecoverQuestion() const;
    bool recoveringQuestion() const { return recoveringQuestion_; }
    QString recoveryStatus() const { return recoveryStatus_; }
    QStringList recoveredQuestions() const { return recoveredQuestions_; }
    int recoveredQuestionIndex() const { return recoveredQuestionIndex_; }

    Q_INVOKABLE bool createProfile(const QString &name);
    Q_INVOKABLE bool renameProfile(const QString &name);
    Q_INVOKABLE void deleteProfile();
    Q_INVOKABLE void importResume(const QString &path);
    Q_INVOKABLE void setActiveResume(qint64 id);
    Q_INVOKABLE void renameResume(qint64 id, const QString &label);
    Q_INVOKABLE void deleteResume(qint64 id);
    Q_INVOKABLE void reparseResume();
    Q_INVOKABLE void openResume();
    Q_INVOKABLE bool addSupplementaryNote(const QString &text);
    Q_INVOKABLE void updateFact(qint64 id, const QString &content, const QString &status);
    Q_INVOKABLE bool saveJob(const QString &url, const QString &company, const QString &title,
                             const QString &location, const QString &notes, const QString &description, qint64 editId = 0);
    Q_INVOKABLE void fetchJob(const QString &url);
    Q_INVOKABLE void deleteJob(qint64 id);
    Q_INVOKABLE void openJobUrl();
    Q_INVOKABLE void generatePreparation(int talkTrackCount, int libraryCount);
    Q_INVOKABLE bool loadTalkTrackTemplates();
    Q_INVOKABLE bool addTalkTrackQuestion(const QString &canonical, const QString &spoken);
    Q_INVOKABLE QVariantList talkTrackImportSources() const;
    Q_INVOKABLE bool importTalkTrack(qint64 sourcePreparationId);
    Q_INVOKABLE bool saveTalkTrack(qint64 questionId, const QString &canonical, const QString &spoken);
    Q_INVOKABLE bool deleteTalkTrackQuestion(qint64 questionId);
    Q_INVOKABLE bool undoDeleteTalkTrack();
    Q_INVOKABLE void loadExampleInterview();
    Q_INVOKABLE void applyAiPreset(const QString &preset);
    Q_INVOKABLE void signInWithChatGpt();
    Q_INVOKABLE void disconnectChatGpt();
    Q_INVOKABLE void testChatGptInference();
    Q_INVOKABLE void refreshChatGptModels();
    Q_INVOKABLE void selectChatGptModel(const QString &slug);
    Q_INVOKABLE void detectOllama();
    Q_INVOKABLE void refreshOllamaModels(bool announce = true);
    Q_INVOKABLE void testOllamaGeneration();
    Q_INVOKABLE void testOllamaEmbedding();
    Q_INVOKABLE void pullOllamaModel(const QString &model);
    Q_INVOKABLE void useOllamaOffer(const QString &name, const QString &role);
    Q_INVOKABLE void downloadWhisperModel(const QString &name);
    Q_INVOKABLE void useWhisperOffer(const QString &name);
    Q_INVOKABLE void importWhisperModel(const QString &path);
    Q_INVOKABLE void chooseResumeFile();
    Q_INVOKABLE void chooseWhisperFile();
    Q_INVOKABLE void chooseQuestionBankFiles();
    Q_INVOKABLE void addQuestionBankFiles(const QList<QUrl> &files);
    Q_INVOKABLE void removeQuestionBankFile(const QString &path);
    Q_INVOKABLE void refreshQuestionBank();
    Q_INVOKABLE void installResource(const QString &file);
    Q_INVOKABLE void loadWhisperModel();
    Q_INVOKABLE QStringList whisperCatalog() const;
    Q_INVOKABLE void startAudioTest();
    Q_INVOKABLE void stopAudioTest();
    Q_INVOKABLE void startPracticeListening();
    Q_INVOKABLE void stopPracticeListening();
    Q_INVOKABLE QUrl downloadsDirectory() const;
    Q_INVOKABLE void replayWavFile(const QString &path);
    Q_INVOKABLE void toggleExampleWav();
    Q_INVOKABLE QString exampleRecordingPath() const;
    Q_INVOKABLE void cancelGeneration();
    Q_INVOKABLE void approveAnswer(qint64 answerId, bool approved);
    Q_INVOKABLE bool saveAnswer(qint64 answerId, const QString &spoken, const QString &detailed);
    Q_INVOKABLE void wordsmithAnswer(const QString &target, const QString &question, const QString &answer);
    Q_INVOKABLE void draftTalkTrackAnswer(const QString &question, const QString &notes = {});
    Q_INVOKABLE void retryLiveAnswer();
    Q_INVOKABLE void recoverRecentQuestion();
    Q_INVOKABLE void chooseRecoveredQuestion(int index);
    Q_INVOKABLE void practiceAsk(const QString &question);
    Q_INVOKABLE void injectTranscript(const QString &text, bool finalSegment);
    QVariantMap liveMaterials() const { return liveMaterials_; }
    QString noteSaveStatus() const { return noteSaveStatus_; }
    QString preparationProvider() const { return preference(QStringLiteral("ai.preparation"), QStringLiteral("openai")); }
    bool materialBusy() const { return materialBusy_; }
    Q_INVOKABLE QVariantMap interviewMaterials() const;
    Q_INVOKABLE bool saveInterviewMaterials(const QString &intro, const QStringList &questions, const QString &outro);
    Q_INVOKABLE void draftMaterial(const QString &section, const QString &draft, bool polish);
    Q_INVOKABLE void toggleNoteBold(QQuickTextDocument *editor, int start, int end, bool joinInsertion);
    Q_INVOKABLE bool toggleNoteBullets(QQuickTextDocument *editor, int start, int end, bool emptyOnly);
    Q_INVOKABLE void editCallDocument(QQuickTextDocument *editor);
    Q_INVOKABLE void editCallNotes(const QString &text);
    Q_INVOKABLE void flushCallNotes();
    Q_INVOKABLE QVariantList callHistory(const QString &scope = {}) const;
    Q_INVOKABLE void deleteCallNotes(qint64 id);
    Q_INVOKABLE void showNotes() { emit notesRequested(); }
    Q_INVOKABLE void startSession(bool acknowledge);
    Q_INVOKABLE void startWithTranscript(int mode, const QString &mic, int days, bool confirmed);
    Q_INVOKABLE void stopSession();
    Q_INVOKABLE void togglePause();
    Q_INVOKABLE void setRefinementEnabled(bool enabled);
    Q_INVOKABLE void snapOverlays(QWindow *question, QWindow *notes, const QString &screenName);
    Q_INVOKABLE QVariantList displayScreens() const;
    Q_INVOKABLE bool setOverlayBlur(QWindow *window, bool enabled, const QRect &area, int cornerRadius);
    Q_INVOKABLE void setOverlayKeepAbove(QWindow *window, bool enabled);
    Q_INVOKABLE void pinAnswer();
    Q_INVOKABLE void resetQuestion();
    Q_INVOKABLE void saveApiKey(const QString &key, bool sessionOnly);
    Q_INVOKABLE void testApiConnection();
    Q_INVOKABLE void refreshAudioDevices();
    Q_INVOKABLE void setMeterVisible(bool visible);
    Q_INVOKABLE void selectAudioDevice(const QString &device);
    Q_INVOKABLE QString preference(const QString &key, const QString &fallback = QString()) const;
    Q_INVOKABLE void setPreference(const QString &key, const QString &value);
    Q_INVOKABLE void setMatchTuning(double lexical, double semantic, double confirm, double gap);

signals:
    void pageChanged();
    void statusChanged();
    void dataChanged();
    void liveMaterialsChanged();
    void questionsToAskChanged();
    void materialBusyChanged();
    void materialReady(const QString &section, const QStringList &suggestions, const QString &error);
    void noteSaveStatusChanged();
    void callHistoryChanged();
    void notesRequested();
    void sessionChanged();
    void audioLevelChanged();
    void meterStatusChanged();
    void audioDevicesChanged();
    void settingsChanged();
    void overlayPlacementFinished(QWindow *notes, const QString &error);
    void overlayKeepAboveFinished(QWindow *window, bool known, bool enabled, const QString &error);
    void modelDownloadsChanged();
    void resourcesChanged();
    void undoChanged();
    void wordsmithChanged();
    void wordsmithFinished(const QString &target, const QString &answer);
    void talkTrackDraftBusyChanged();
    void talkTrackDraftChunk(const QString &chunk);
    void talkTrackDraftFinished(const QString &answer, const QString &error);

private:
    friend class CalendarController;
    friend class AccountController;
    friend class DebriefController;
    friend class Development;
    friend class OpportunityTracker;
    friend class SpeechHistory;
    bool canChangeWorkspace();
    void startSessionImpl(bool acknowledge, bool development, int mode = 0, const QString &mic = {}, int days = 90, bool confirmed = false);
    Development development_{this};
    bool beginWavReplay(const QString &path);
    bool usingWavInput() const;
    void setStatus(const QString &status);
    bool beginModelDownload(const QString &key, const QString &name, bool perLayer);
    void updateModelDownload(const QString &key, qint64 bytes, qint64 total, const QString &stage = {});
    void finishModelDownload(const QString &key, bool success);
    void reloadQuestions();
    RetrievalHit savedAnswerFor(const QString &speech) const;
    void handleUtterance(const QString &text, bool commit, qint64 endSample = -1, bool example = false);
    void applyUtterance(const QString &text, bool commit, const std::optional<QVector<float>> &embedding, bool allowModel,
                        bool recovered = false, qint64 endSample = -1, const QString &decidedAnswer = {});
    bool usesChatGptQuestionCheck() const;
    void speechResumed();
    void cancelQuestionCheck();
    void checkLiveQuestion(const QString &latestSpeech, qint64 endSample, bool predict = false);
    void applyMatchTuning();
    void indexQuestionMeanings();
    bool wantsSemanticMatch() const;
    void clearQuestionState(const QString &previous = {});
    void resetSpeech();
    void finishWhisperWindow();
    void requestLiveEdit(const RetrievalHit &hit, const QString &utterance);
    qint64 ensureLibraryPreparation();
    void importQuestionBank(const QStringList &paths);
    void resourceFinished(const QString &file, const QString &error);
    void requestGenerated(const QString &utterance);
    void watchLiveAnswer(const QString &token);
    void cancelLiveAnswer();
    void continueGeneration();
    void dispatchText(const QString &purpose, const QString &modelHint, const QString &instructions, const QString &input,
                      const QJsonObject &schema, int maxTokens, const std::function<void(CompletionResult)> &done,
                      const std::function<void(const QString &)> &onChunk = {}, int numPredict = 0,
                      double temperature = -1, QPointer<QNetworkReply> *localRequest = nullptr);
    bool providerReady(const QString &purpose, QString *message) const;
    void noteAudio(const QByteArray &pcm24k);
    void appendWhisperPcm(const QByteArray &mono16, bool live);
    bool prepareWhisperModel();
    void transcribeWindow();
    void transcribeRecovery();
    void resetRecovery();
    void rememberAnsweredQuestion();
    void publishHeard(const QString &text);
    bool filePickerOpen_ = false;
    void chooseLocalFiles(const FilePickerOptions &options, std::function<void(const QList<QUrl> &)> apply);
    void assignOllamaModels(const QVector<OllamaModel> &models);
    QString candidateContext() const;
    void refreshTranscriptVocabulary();
    QString liveContext(const QString &question) const;
    void restoreWorkspace();
    void resolvePreparation();
    bool ensurePreparation();
    void rememberWorkspace();
    void selectFallbackProfile();
    void refreshPreview();
    QString normalizeUrl(const QString &url) const;
    QVariantMap currentResume() const;
    QVariantMap currentJob() const;

    AccountController account_{this};
    bool apiStored_ = false;
    std::unique_ptr<Database> db_;
    OpportunityTracker tracker_{this, *db_};
    std::unique_ptr<SpeechHistory> history_;
    OpenAiClient ai_;
    AudioCaptureService *audio_ = nullptr;
    bool sleeping_ = false, resumeRequired_ = false;
    void systemSleepChanged(bool sleeping);
    void startRemoteTranscription();
    void syncMeter();
    void updateAudioLevel(float level);
    void setMeterStatus(const QString &message);
    std::unique_ptr<AudioCaptureService> meterSource_;
    QString meterDevice_;
    QString meterStatus_;
    bool meterVisible_ = false;
    QTimer meterDecay_;
    Retriever retriever_;
    Retriever talkRetriever_;
    Retriever approvedTracks_;
    MatchStabilizer stabilizer_;
    ConversationState conversation_;
    TranscriptReconciler transcripts_;
    QNetworkAccessManager http_;
    ResourceDownloads downloads_;
    QString resourceMessage_;

    QString page_ = QStringLiteral("dashboard");
    QString status_;
    QString statusLevel_ = QStringLiteral("info");
    qint64 profileId_ = 0;
    qint64 resumeId_ = 0;
    qint64 jobId_ = 0;
    qint64 preparationId_ = 0;
    QString preparationNotice_;
    QString previewKind_ = QStringLiteral("empty");
    QStringList previewPages_;
    QString extractedText_;
    QProcess *previewProcess_ = nullptr;
    std::shared_ptr<QTemporaryDir> previewDirectory_;
    qint64 sessionId_ = 0;
    qint64 callProfile_ = 0;
    qint64 callJob_ = 0;
    QVariantMap liveMaterials_;
    bool materialBusy_ = false;
    QTimer noteTimer_;
    QString noteSaveStatus_;
    QString callText_;
    qint64 pendingNoteSession_ = 0;
    QString sessionState_ = QStringLiteral("ready");
    QString liveQuestion_;
    QString confirmedQuestion_;
    QuestionRecord undoQuestion_;
    bool canUndoDelete_ = false;
    QTimer undoTimer_;
    QString previousQuestion_;
    QString previousDisplayed_;
    QString preparedAnswer_;
    QString refinedAnswer_;
    QStringList talkingPoints_;
    QString transcript_;
    QVariantList transcriptWords_;
    QStringList previousHeard_;
    QString previousHeardText_;
    int lockedHeard_ = 0;
    double matchConfidence_ = 0;
    QString recognizedQuestion_;
    QString predictedQuestion_;
    QString questionStatus_ = QStringLiteral("identifying");
    bool answerFromEarlier_ = false;
    QString answerSource_ = QStringLiteral("none");
    bool transcribing_ = false;
    bool collecting_ = false;
    bool checkingQuestion_ = false;
    QString predictedSpeech_;
    QString decisionPreview_;
    std::function<void()> confirmPrediction_;
    bool predictionAttempted_ = false;
    int questionCheckSerial_ = 0;
    qint64 latestSpeechStart_ = -1;
    qint64 stableQuestionId_ = 0;
    qint64 rewriteQuestionId_ = 0;
    QuestionTurn turn_;
    QString priorSpeech_;
    QString lastUtterance_;
    QString generatedFor_;
    QString liveAnswer_;
    QString verificationWarning_;
    int calculationCount_ = 0;
    QString pendingFigures_;
    QString liveAnswerError_;
    QString interpretedQuestion_;
    QString editedForUtterance_;
    qint64 libraryPreparationId_ = 0;
    int libraryQuestionCount_ = 0;
    QVector<QuestionRecord> activeQuestions_;
    QVariantList talkTrackQuestions_;
    QuestionBankModel questionBank_;
    int remoteSilenceBytes_ = 0;
    bool refining_ = false;
    float audioLevel_ = 0;
    bool overlayOpen_ = false;
    bool paused_ = false;
    bool generationCancelled_ = false;
    int generationToken_ = 0;
    int refinementSerial_ = 0;
    QString audioDevice_ = QStringLiteral("default");
    QString activeQuestionToken_;
    QPointer<QNetworkReply> liveOllamaReply_;
    QString chatgptStatus_ = QStringLiteral("Not signed in");
    QString ollamaStatus_ = QStringLiteral("Not checked");
    bool ollamaReachable_ = false;
    bool localOllama_ = false;
    QString whisperStatus_ = QStringLiteral("No model loaded");
    struct ModelDownload {
        QString key;
        QString name;
        bool perLayer;
        double progress = -1.0;
        QString stage;
    };
    QList<ModelDownload> modelDownloads_;
    QString completedModelDownload_;
    QTimer modelDownloadCompletionTimer_;
    TranscriptVocabulary vocabulary_;
    QString matchReason_;
    QString retrievalTrace_;
    QString meaningStatus_ = QStringLiteral("Question meanings are not indexed yet.");
    double lexicalWeight_ = 0.25;
    double semanticWeight_ = 0.75;
    double confirm_ = 0.80;
    double gap_ = 0.05;
    int matchSerial_ = 0;
    int wordsmithSerial_ = 0;
    bool wordsmithBusy_ = false;
    QString talkTrackDraftStage_;
    bool talkTrackDraftBusy_ = false;
    QString wordsmithTarget_;
    int indexSerial_ = 0;
    QVector<float> lastQueryVector_;
    QString generationStatus_;
    int audioFrameCount_ = 0;
    void refreshTranscriptionProvider();
    QString transcriptionProvider_;
    bool localTranscriptionFallback_ = false;
    bool speechDetected_ = false;
    bool waitingForZoom_ = false;
    bool audioTestOnly_ = false;
    bool practiceListening_ = false;
    struct WindowResult {
        QString text;
        QString conflict;
        bool failed = false;
        qint64 elapsedMs = 0;
    };
    QFuture<WindowResult> whisperFuture_;
    struct ModelResult {
        QString status;
        bool loaded = false;
        bool preview = false;
        bool numbers = false;
    };
    QFuture<ModelResult> modelFuture_;
    bool modelLoading_ = false, modelQueued_ = false;
    bool whisperBusy_ = false;
    int whisperSerial_ = 0;
    QTimer speechEndpointTimer_;
    QTimer pauseProbeTimer_;
    QElapsedTimer lastVoice_;
    qint64 decodingProbe_ = -1;
    qint64 previewStart_ = -1;
    QString previewFigures_;
    int pauseDuration() const;
    void considerPause(qint64 voiceEnd, qint64 firstSample, qint64 endSample,
                       const WindowResult &result, const QString &joined, bool example);
    LiveWhisper liveWhisper_;
    std::atomic_bool cancelPreview_{false};
    RecoveryAudio recentAudio_;
    qint64 audioSamplesSeen_ = 0;
    qint64 recoverySnapshotEnd_ = 0;
    qint64 recoveredThrough_ = -1;
    qint64 liveQuestionEndSample_ = -1;
    int liveTurnRevision_ = 0;
    int recoveryTurnRevision_ = 0;
    int recoverySerial_ = 0;
    bool recoveringQuestion_ = false;
    QByteArray pendingRecoveryAudio_;
    using RecoveryDecode = QPair<QStringList, QString>;
    QFuture<RecoveryDecode> recoveryFuture_;
    QString recoveryStatus_;
    ConversationState recoveryContext_;
    QStringList recoveredQuestions_;
    int recoveredQuestionIndex_ = -1;
    QStringList answeredQuestions_;
    QString accumulatedTranscript_;
    int talkTrackTarget_ = 30;
    int libraryTarget_ = 300;
    QVariantList ollamaModels_;
    ChatGptAuth::Models chatgptModels_;
    QString modelAccount_;
    int modelRequest_ = 0;
    bool chatgptRefreshing_ = false;
    QTimer *replayTimer_ = nullptr;
    QString examplePlayback_ = QStringLiteral("stopped");
    bool replayQuestionList_ = false;
    QByteArray replayPcm_;
    int replayOffset_ = 0;
    int replayRate_ = 16000;
    int replayChannels_ = 1;
    OllamaClient ollama_;
    ChatGptAuth chatgpt_;
    DebriefController debrief_{this};
    CalendarController calendar_{this};
    WhisperEngine whisper_;
    WhisperEngine previewWhisper_;
    bool useBasePreview_ = false;
    WhisperEngine numberVerifier_;
    bool verifyNumbers_ = false;
    QByteArray speechBuffer_;
    bool inSpeech_ = false;
};

}  // namespace ic
