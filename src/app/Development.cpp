#include "app/Development.h"
#include "app/Backend.h"

#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QStandardPaths>

namespace ic {
namespace {
constexpr int answerTimeoutMs = 35000;
const QString zoomOnly = QStringLiteral("Zoom only");
const QString folderKey = QStringLiteral("development.followUpsFolder");

bool readableRecording(const QFileInfo &file)
{
    return file.isFile() && file.isReadable();
}
}

Development::Development(Backend *backend)
    : QObject(backend), backend_(backend), clipResults_(clips_.size())
{
    deadline_.setSingleShot(true);
    deadline_.setTimerType(Qt::PreciseTimer);
    connect(&deadline_, &QTimer::timeout, this, [this] {
        // The request has its own startup, inactivity and overall limits.
        // Keep the shorter deadline for clips that never commit a question.
        if (backend_->refining_ && backend_->liveOllamaReply_ && lastRevision_ != backend_->liveTurnRevision_) {
            deadline_.start(answerTimeoutMs);
            return;
        }
        auto &result = clipResults_[current_];
        result.state = "Timeout";
        result.heard = backend_->transcript_;
        result.reason = lastRevision_ == backend_->liveTurnRevision_
            ? QStringLiteral("No question committed within 35 seconds of playback ending.")
            : QStringLiteral("The answer did not finish within 35 seconds of playback ending.");
        finishClip();
    });
    // Read the settled overlay, after synchronous retrieval and arithmetic checks.
    connect(backend_, &Backend::sessionChanged, this, &Development::observeAnswer, Qt::QueuedConnection);
    connect(backend_, &Backend::dataChanged, this, [this] {
        if (initialized_ && !listening_ && !playing())
            refresh();
    });
}

QString Development::folder() const
{
    const auto chosen = backend_->preference(folderKey);
    if (!chosen.isEmpty())
        return chosen;
    const auto root = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const auto location = QDir(root).filePath("Questions/Follow-ups");
    return QDir(location).exists() ? location : QDir::home().filePath("Documents/Questions/Follow-ups");
}

void Development::chooseFolder()
{
    if (playing() || listening_)
        return;
    auto initial = folder();
    if (!QDir(initial).exists())
        initial = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    backend_->chooseLocalFiles({.title = QStringLiteral("Choose the Follow-ups folder"),
                                .directory = initial, .selectFolder = true},
                               [this](const QList<QUrl> &files) { setFolder(files.first().toLocalFile()); });
}

void Development::setFolder(const QString &path)
{
    if (playing() || listening_ || path.isEmpty())
        return;
    const auto root = QDir::cleanPath(path);
    int found = 0;
    for (const auto &test : clips_)
        if (readableRecording(QFileInfo(test.recordingPath(root))))
            ++found;
    if (!found) {
        backend_->setStatus("No recordings found. Choose the Follow-ups folder containing the Question subfolders.");
        return;
    }
    const bool changed = root != folder();
    if (!backend_->db_->setPreference(folderKey, root)) {
        backend_->setStatus("Could not save the recordings folder.");
        return;
    }
    if (changed) {
        clipResults_.fill({});
        emit folderChanged();
    }
    emit recordingsChanged();
    backend_->setStatus(QStringLiteral("Found %1 of %2 follow-up recordings.").arg(found).arg(clips_.size()));
}

QVariantList Development::rows(const QVector<DevelopmentCase> &cases, const QVector<Result> &results) const
{
    QVariantList list;
    const auto root = folder();
    for (int i = 0; i < cases.size(); ++i) {
        const auto &test = cases[i];
        const auto &row = results[i];
        const QFileInfo file(test.recordingPath(root));
        const bool available = !test.scenario || readableRecording(file);
        list.append(QVariantMap{{"source", test.source}, {"question", test.question},
            {"expected", test.expected}, {"scenario", test.scenario}, {"turn", test.turn},
            {"state", available ? row.state : QStringLiteral("Missing")}, {"available", available},
            {"heard", row.heard}, {"answer", row.answer}, {"answerSource", row.source}, {"matched", row.matched},
            {"reason", available ? row.reason : file.filePath()}});
    }
    return list;
}

QVariantList Development::script() const { return rows(script_, zoomResults_); }
QVariantList Development::recordings() const { return rows(clips_, clipResults_); }

QString Development::progress() const
{
    if (!playing())
        return {};
    const auto &test = clips_[current_];
    return QStringLiteral("%1 · %2 · %3").arg(test.source,
        test.turn ? QStringLiteral("Follow-up %1").arg(test.turn) : QStringLiteral("Opener"),
        clipResults_[current_].state);
}

void Development::refresh()
{
    if (playing() || listening_)
        return;
    initialized_ = true;
    auto next = developmentScript(backend_->activeQuestions_);
    if (next != script_) {
        unmatched_.clear();
        script_ = std::move(next);
        zoomResults_.fill({}, script_.size());
        emit scriptChanged();
    }
    emit recordingsChanged();
}

void Development::copyScript()
{
    QStringList questions;
    for (const auto &test : script_)
        questions << QStringLiteral("%1. %2").arg(questions.size() + 1).arg(test.question);
    if (questions.isEmpty())
        return;
    QGuiApplication::clipboard()->setText(questions.join("\n\n"));
    backend_->setStatus(QStringLiteral("Copied %1 questions without answers or labels.").arg(questions.size()));
}

void Development::resetResults()
{
    if (playing() || listening_)
        return;
    ++serial_;
    unmatched_.clear();
    zoomResults_.fill({});
    clipResults_.fill({});
    emit scriptChanged();
    emit recordingsChanged();
}

void Development::startZoom()
{
    if (backend_->history()->active()) {
        backend_->setStatus("Finish the recorded interview before starting a Zoom test.");
        return;
    }
    if (playing() || listening_ || backend_->audioTestOnly_ || backend_->practiceListening_
        || backend_->examplePlayback_ != "stopped") {
        backend_->setStatus("Stop the other audio test first.");
        return;
    }
    if (!backend_->audioDevices().contains(zoomOnly)) {
        backend_->setStatus("Zoom-only capture is unavailable on this device.");
        return;
    }
    if (backend_->sessionOpen() && backend_->audioDevice_ != zoomOnly) {
        backend_->setStatus("Stop the current session before switching to Zoom only.");
        return;
    }
    refresh();
    startedSession_ = !backend_->sessionOpen();
    if (startedSession_) {
        previousDevice_ = backend_->audioDevice_;
        backend_->selectAudioDevice(zoomOnly);
        backend_->startSessionImpl(true,true);
        if (!backend_->sessionOpen()) {
            backend_->audioDevice_ = previousDevice_;
            emit backend_->audioDevicesChanged();
            startedSession_ = false;
            return;
        }
    }
    ++serial_;
    pendingZoomRow_ = -1;
    nextZoomRow_ = -1;
    unmatched_.clear();
    zoomResults_.fill({});
    listening_ = true;
    emit scriptChanged();
}

void Development::sessionEnded()
{
    if (!listening_)
        return;
    ++serial_;
    listening_ = false;
    for (auto &result : zoomResults_) {
        if (result.state == "Heard")
            result.state = "Stopped";
    }
    if (startedSession_) {
        backend_->audioDevice_ = previousDevice_;
        emit backend_->audioDevicesChanged();
        startedSession_ = false;
    }
    emit scriptChanged();
}

void Development::heardSpeech(const QString &text)
{
    pendingZoomRow_ = -1;
    const int index = developmentMatch(script_, text, nextZoomRow_);
    if (index < 0) {
        unmatched_ = text;
        emit scriptChanged();
        return;
    }
    unmatched_.clear();
    auto &row = zoomResults_[index];
    row = {"Heard", text, {}, {}, {}, row.attempt + 1};
    if (!script_[index].heard(text)) {
        row.state = "Misheard";
        row.reason = "The transcript differs from the question and its saved variants.";
        emit scriptChanged();
        return;
    }
    QTimer::singleShot(answerTimeoutMs, Qt::PreciseTimer, this, [this, index, run = serial_, attempt = row.attempt] {
        if (run != serial_ || zoomResults_[index].attempt != attempt)
            return;
        auto &result = zoomResults_[index];
        if (result.state == "Heard") {
            result.state = "Timeout";
            result.reason = "No matching final answer within 35 seconds.";
            emit scriptChanged();
        }
    });
    emit scriptChanged();
}

void Development::questionCommitted(bool recovered)
{
    pendingZoomRow_ = developmentMatch(script_, backend_->liveQuestion_, nextZoomRow_);
    if (pendingZoomRow_ >= 0) {
        const bool complete = script_[pendingZoomRow_].heard(backend_->liveQuestion_);
        nextZoomRow_ = pendingZoomRow_ + (complete ? 1 : 0);
    }
    recovered_ = recovered;
}

void Development::observeAnswer()
{
    if ((!listening_ && !playing()) || backend_->refining_ || backend_->checkingQuestion_
        || backend_->collecting_ || backend_->liveQuestion_.isEmpty() || backend_->paused_)
        return;
    if (playing()) {
        if (lastRevision_ == backend_->liveTurnRevision_ || !deadline_.isActive()
            || backend_->transcribing_ || backend_->whisperBusy_)
            return;
        lastRevision_ = backend_->liveTurnRevision_;
        grade(current_, true);
        finishClip();
    } else if (pendingZoomRow_ >= 0) {
        const int index = pendingZoomRow_;
        pendingZoomRow_ = -1;
        if (zoomResults_[index].state != "Timeout" || recovered_) {
            grade(index, false);
            emit scriptChanged();
        }
    }
}

void Development::grade(int index, bool recording)
{
    auto &row = recording ? clipResults_[index] : zoomResults_[index];
    const auto &test = recording ? clips_[index] : script_[index];
    ++row.attempt;
    row.heard = backend_->liveQuestion_;
    row.matched = backend_->confirmedQuestion_;
    row.answer = !backend_->liveAnswer_.isEmpty() ? backend_->liveAnswer_
        : !backend_->refinedAnswer_.isEmpty() ? backend_->refinedAnswer_ : backend_->preparedAnswer_;
    row.source = backend_->answerSource_;
    row.reason = backend_->verificationWarning_;
    if (!recording && recovered_) {
        row.state = "Recovered";
        row.reason = "Manual recovery was needed. Repeat the question to test automatic answering.";
    } else if (!recording && !test.heard(row.heard)) {
        row.state = "Misheard";
        row.reason = "The transcript differs from the question and its saved variants.";
    } else if (row.answer.trimmed().isEmpty() || !backend_->liveAnswerError_.isEmpty()) {
        row.state = "No answer";
        row.reason = backend_->liveAnswerError_.isEmpty() ? QStringLiteral("The overlay had no answer.") : backend_->liveAnswerError_;
        if (row.reason.contains("timed out", Qt::CaseInsensitive) || row.reason.contains("too long", Qt::CaseInsensitive))
            row.state = "Timeout";
    } else if (!recording && !test.correctSource(row.source, backend_->stableQuestionId_)) {
        row.state = "Wrong source";
        row.reason = test.expectedSource == "generated" ? "Expected a new answer outside the saved questions."
            : test.expectedSource == "talk_track" ? "Expected this question’s saved Talk Track response."
                                                 : "Expected this question’s saved Question Bank response.";
    } else if (!row.reason.isEmpty() && !row.reason.startsWith("Check audio:")) {
        row.state = "Review";
    } else if (test.accepts(row.answer, row.heard)) {
        row.state = "Passed";
    } else {
        row.state = "Review";
        if (row.reason.isEmpty())
            row.reason = test.requirements.isEmpty() ? "The answer differs from the saved response."
                                                     : "Could not verify all required figures or assumptions.";
    }
}

void Development::play(int first, int last)
{
    if (playing() || listening_ || backend_->sessionOpen() || backend_->audioTestOnly_
        || backend_->practiceListening_ || backend_->examplePlayback_ != "stopped") {
        backend_->setStatus("Stop the other session or audio test before playing recordings.");
        return;
    }
    if (first < 0 || first > last || last >= clips_.size())
        return;
    const auto root = folder();
    for (int i = first; i <= last; ++i) {
        const QFileInfo file(clips_[i].recordingPath(root));
        if (!readableRecording(file)) {
            backend_->setStatus("Missing recording: " + file.filePath());
            emit recordingsChanged();
            return;
        }
    }
    if (clips_[first].turn > 0)
        backend_->clearQuestionState();
    ++serial_;
    current_ = first;
    last_ = last;
    for (int i = first; i <= last; ++i)
        clipResults_[i] = {"Queued"};
    startClip();
}

void Development::startClip()
{
    const auto &test = clips_[current_];
    if (test.turn == 0)
        backend_->clearQuestionState();
    lastRevision_ = backend_->liveTurnRevision_;
    clipResults_[current_].state = "Playing";
    emit recordingsChanged();
    if (!backend_->beginWavReplay(test.recordingPath(folder()))) {
        clipResults_[current_].state = "Error";
        clipResults_[current_].reason = backend_->status();
        stop();
    }
}

void Development::playbackEnded()
{
    clipResults_[current_].state = "Waiting for answer";
    deadline_.start(answerTimeoutMs);
    emit recordingsChanged();
}

void Development::finishClip()
{
    deadline_.stop();
    if (clipResults_[current_].state == "Timeout") {
        backend_->cancelLiveAnswer();
        backend_->refining_ = false;
        backend_->resetSpeech();
    }
    emit recordingsChanged();
    QTimer::singleShot(150, this, [this, run = serial_] {
        if (run != serial_)
            return;
        if (current_ == last_) {
            stop();
            backend_->setStatus("Recording test finished. Expand a result to see the overlay answer.");
        } else {
            ++current_;
            startClip();
        }
    });
}

void Development::stop()
{
    if (listening_) {
        if (startedSession_)
            backend_->stopSession();
        else
            sessionEnded();
        return;
    }
    if (!playing())
        return;
    ++serial_;
    deadline_.stop();
    for (int i = current_; i <= last_; ++i) {
        auto &state = clipResults_[i].state;
        if (state == "Playing" || state == "Waiting for answer" || state == "Queued")
            state = "Stopped";
    }
    if (clipResults_[current_].state == "Stopped")
        backend_->setStatus("Recording test stopped.");
    current_ = -1;
    if (backend_->replayTimer_)
        backend_->replayTimer_->stop();
    backend_->audio_->stopPlayback();
    backend_->examplePlayback_ = "stopped";
    backend_->sessionState_ = "ready";
    ++backend_->refinementSerial_;
    backend_->clearQuestionState();
    emit recordingsChanged();
}
} // namespace ic
