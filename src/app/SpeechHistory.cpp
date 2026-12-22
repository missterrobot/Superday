#include "app/SpeechHistory.h"
#include "app/Backend.h"
#include "platform/common/AudioCapture.h"
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QSqlQuery>
#include <QStandardPaths>

namespace ic
{
SpeechHistory::SpeechHistory(Backend *owner, InterviewVault &vault)
    : QObject(owner), b(owner), store_(owner->db_->sql(), vault), writer_(owner->db_->sql().databaseName(), vault)
{
    connect(b, &Backend::dataChanged, this, &SpeechHistory::changed);
    connect(b, &Backend::callHistoryChanged, this, &SpeechHistory::changed);
    connect(this, &SpeechHistory::expired, this, &SpeechHistory::changed);
    mic_ = b->audio_->createMicrophone(this);
    if (mic_) {
        connect(mic_, &AudioCaptureService::devicesChanged, this, &SpeechHistory::devicesChanged);
        connect(mic_, &AudioCaptureService::captureOverrun, this, [this] {
            if (!both() || paused() || muted_)
                return;
            writer_.gap(1, qMax<qint64>(0, lastMic_), elapsed(), "Microphone input fell behind");
            warn("Microphone audio fell behind. Some speech is missing.");
        });
        connect(mic_, &AudioCaptureService::captureError, this, [this] { sourceState(true, false); });
        connect(mic_, &AudioCaptureService::captureState, this, [this](const QString &state) {
            if (state == "listening")
                sourceState(true, true);
        });
        connect(mic_, &AudioCaptureService::pcmReady, this, [this](const QByteArray &pcm) {
            if (!both() || muted_ || paused())
                return;
            const auto end = mic_->packetTime() - origin_;
            if (end - pcm.size() / 48 < micAfter_)
                return;
            sourceState(true, true);
            lastMic_ = end;
            if (!writer_.audio(1, AudioConvert::toPcm16Mono(pcm, AudioFormat{24000, 1}, 16000), 0, end))
                warn("Transcript buffer full. Some speech is missing.");
        });
    }
    connect(&writer_, &TranscriptWriter::warning, this, [this](qint64, const QString &message) { warn(message); });
    connect(&writer_, &TranscriptWriter::completed, this, [this](qint64 id, bool ok) {
        pending_.remove(id);
        if (!ok)
            warn("Transcript incomplete. Check free space and interview storage.");
        emit changed();
        if (!b->sessionOpen())
            b->tracker_.refresh();
    });
    connect(&cleanup_, &QTimer::timeout, this, [this] {
        if (!b->sessionOpen() && b->db_->isOpen()) {
            const auto now = QDateTime::currentSecsSinceEpoch();
            if (!TranscriptStore::expire(b->db_->sql(), now))
                warn("Could not remove expired transcripts.");
            emit expired();
        }
    });
    cleanup_.start(60000);
}
SpeechHistory::~SpeechHistory() { shutdown(); }
void SpeechHistory::shutdown()
{
    stop();
    writer_.shutdown();
}
void SpeechHistory::prioritizeLive(bool value) { writer_.live(value); }
void SpeechHistory::warn(const QString &message)
{
    if (warning_ == message)
        return;
    warning_ = message;
    emit changed();
}
QStringList SpeechHistory::microphones() const { return mic_ ? mic_->devices() : QStringList{}; }
QVariantMap SpeechHistory::lastResult() const
{
    if (!lastSession_ || b->sessionOpen() || pending_.contains(lastSession_))
        return {};
    // Confirm what actually reached disk without decrypting an entire call.
    QSqlQuery q(b->db_->sql());
    q.prepare("SELECT r.state, i.id, EXISTS(SELECT 1 FROM interview_speech s WHERE s.session_id=r.session_id AND s.gap=0) "
              "FROM transcript_runs r JOIN interview_sessions l ON l.session_id=r.session_id "
              "JOIN interviews i ON i.id=l.interview_id JOIN applications a ON a.id=i.app_id "
              "WHERE r.session_id=? AND a.profile_id=? AND (r.expires IS NULL OR r.expires>unixepoch())");
    q.addBindValue(lastSession_);
    q.addBindValue(b->profileId_);
    if (!q.exec() || !q.next())
        return {};
    return {{"session", lastSession_}, {"state", q.value(0)}, {"meeting", q.value(1)}, {"speech", q.value(2).toBool()}};
}

void SpeechHistory::transcriptionFailed()
{
    if (active())
        warn("Transcription failed. Check transcription settings. Speech may be missing.");
}

void SpeechHistory::refreshDevices()
{
    if (mic_ && (!active() || paused()))
        mic_->refreshDevices();
}
QString SpeechHistory::status() const
{
    if (!active())
        return finishing() ? "Finishing transcript locally. Keep Superday open." : QString();
    if (paused())
        return "Saving paused";
    if (b->sessionState_ == "error")
        return "Check transcription";
    const bool zoom = b->audioDevice_ == "Zoom only";
    QString text = disconnected_[0] >= 0 ? (zoom ? "Waiting for Zoom" : "Waiting for audio")
                                          : (zoom ? "Saving Zoom transcript" : "Saving output transcript");
    if (both_)
        text += muted_ ? " · Mic muted" : disconnected_[1] >= 0 ? " · Mic unavailable" : " · Mic on";
    return text;
}
qint64 SpeechHistory::elapsed() const { return AudioCaptureService::clockMs() - origin_; }
bool SpeechHistory::requiresConfirmation() const
{
#ifdef SUPERDAY_INTERNAL_TESTING
    return false;
#else
    return true;
#endif
}
bool SpeechHistory::validate(int mode, const QString &mic, bool confirmed)
{
    if (mode == 0)
        return true;
    if (b->examplePlayback_ != "stopped" || b->audioTestOnly_ || b->practiceListening_) {
        b->setStatus("Stop playback or practice before saving an interview.");
        return false;
    }
    if (mode < 1 || mode > 2 || (requiresConfirmation() && !confirmed)) {
        b->setStatus("Confirm permission to save this transcript.");
        return false;
    }
    if (!b->transcriptionConfigured() || !b->audioDevices().contains(b->audioDevice_)) {
        b->setStatus("Set up transcription and select an available audio source, or turn off Save transcript.");
        return false;
    }
    if (mode == 2 && (!microphones().contains(mic) || !QFileInfo(b->preference("whisper.modelPath")).isFile())) {
        b->setStatus("Choose a microphone and a local Whisper model to include your side.");
        return false;
    }
    return true;
}
void SpeechHistory::begin(qint64 session, int mode, const QString &mic)
{
    warning_.clear();
    lastSession_ = 0;
    if (!mode) {
        emit changed();
        return;
    }
    both_ = mode == 2;
    // The tracker has committed the encrypted transcript destination already.
    writer_.begin(session, both_, b->preference("whisper.modelPath"), b->audioDevice_ != "Zoom only");
    session_ = session;
    origin_ = AudioCaptureService::clockMs();
    allowedAfter_ = remoteFrom_ = b->audioSamplesSeen_;
    zoomAfter_ = -1;
    muted_ = paused_ = livePaused_ = false;
    pausedSince_ = muteSince_ = -1;
    disconnected_[0] = 0;
    disconnected_[1] = both_ ? 0 : -1;
    device_ = mic;
    if (both_)
        updateMic();
    emit changed();
}
void SpeechHistory::updateMic()
{
    if (!both())
        return;
    mic_->stop();
    if (!muted_ && !paused()) {
        micAfter_ = lastMic_ = elapsed();
        disconnected_[1] = micAfter_;
        mic_->start(device_);
    }
}
void SpeechHistory::sourceState(bool mic, bool connected)
{
    if (!active() || paused() || (mic && (!both_ || muted_)))
        return;
    auto &since = disconnected_[int(mic)];
    if (connected == (since < 0))
        return;
    auto now = elapsed();
    if (connected) {
        if (now - since > 1000)
            writer_.gap(mic, since, now, "Audio source unavailable");
        since = -1;
    } else
        since = now;
    emit changed();
}
void SpeechHistory::toggleMute()
{
    if (!both() || paused())
        return;
    muted_ = !muted_;
    if (muted_) {
        muteSince_ = elapsed();
        disconnected_[1] = -1;
    } else {
        writer_.gap(1, muteSince_, elapsed(), "Microphone muted");
        muteSince_ = -1;
    }
    updateMic();
    emit changed();
}
void SpeechHistory::updatePause(bool previous)
{
    if (previous == paused())
        return;
    if (paused()) {
        pausedSince_ = elapsed();
        disconnected_[0] = disconnected_[1] = -1;
    } else {
        const auto now = elapsed();
        writer_.gap(0, pausedSince_, now, "Saving paused");
        if (both_)
            writer_.gap(1, pausedSince_, now, "Saving paused");
        pausedSince_ = -1;
        allowedAfter_ = b->audioSamplesSeen_;
        zoomAfter_ = now;
    }
    updateMic();
    emit changed();
}
void SpeechHistory::livePause(bool value)
{
    if (!active())
        return;
    const bool old = paused();
    livePaused_ = value;
    updatePause(old);
}
void SpeechHistory::toggleSaving()
{
    if (!active() || livePaused_)
        return;
    const bool old = paused();
    paused_ = !paused_;
    updatePause(old);
}
void SpeechHistory::stop()
{
    if (!active())
        return;
    const auto now = elapsed();
    if (both_)
        mic_->stop();
    for (int side = 0; side <= int(both_); ++side) {
        if (disconnected_[side] >= 0)
            writer_.gap(side, disconnected_[side], now, "Audio source unavailable");
        if (pausedSince_ >= 0)
            writer_.gap(side, pausedSince_, now, "Saving paused");
    }
    if (muteSince_ >= 0)
        writer_.gap(1, muteSince_, now, "Microphone muted");
    pending_.insert(session_);
    lastSession_ = session_;
    writer_.end(now);
    session_ = 0;
    commits_.clear();
    items_.clear();
    device_.clear();
    emit changed();
}
void SpeechHistory::zoomAudio(const QByteArray &mono, qint64 endSample)
{
    if (!active() || paused())
        return;
    sourceState(false, true);
    auto stamp = qMax<qint64>(0, b->audio_->packetTime() - origin_);
    if (zoomAfter_ >= 0 && stamp - mono.size() / 32 < zoomAfter_) {
        allowedAfter_ = endSample;
        return;
    }
    if (!writer_.audio(0, mono, endSample, stamp))
        warn("Transcript buffer full. Some speech is missing.");
}
void SpeechHistory::zoomFinal(qint64 session, qint64 first, qint64 last, const QString &text, bool endpoint)
{
    // A decoder window can span a privacy pause. In that case only the buffered, permitted PCM is eligible.
    if (!active() || session != session_ || paused() || first < allowedAfter_ || text.trimmed().isEmpty())
        return;
    if (!writer_.finalText(first, last, text, endpoint))
        warn("Transcript queue full. Some speech is missing.");
}
void SpeechHistory::remoteCommit(qint64 sample)
{
    if (!active())
        return;
    commits_.enqueue({remoteFrom_, sample});
    remoteFrom_ = sample;
}
void SpeechHistory::remoteId(const QString &item)
{
    if (active() && !item.isEmpty() && !commits_.isEmpty() && !items_.contains(item))
        items_.insert(item, commits_.dequeue());
}
void SpeechHistory::remoteFinal(const QString &item, const QString &text)
{
    if (!items_.contains(item))
        return;
    const auto range = items_.take(item);
    zoomFinal(session_, range.first, range.second, text, true);
}
bool SpeechHistory::editable(qint64 session) const { return !b->sessionOpen() && !pending_.contains(session); }
QVariantMap SpeechHistory::read(qint64 session) const
{
    if (b->sessionOpen())
        return {};
    auto result = store_.read(b->profileId_, session);
    if (!result.isEmpty() && pending_.contains(session))
        result["state"] = "Finishing";
    return result;
}
void SpeechHistory::exportText(qint64 id)
{
    if (!editable(id))
        return;
    b->chooseLocalFiles({"Export unencrypted transcript",
                         QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
                         "Plain text",
                         {"*.txt"},
                         false,
                         true},
                        [this, id, profile = b->profileId_](const QList<QUrl> &files) {
                            if (files.isEmpty() || b->profileId_ != profile || !editable(id))
                                return;
                            const auto data = read(id);
                            if (!data.contains("lines"))
                                return;
                            QByteArray body = "Superday  ·  " + data["state"].toString().toUtf8() + "\n\n";
                            for (const auto &line : data["lines"].toList()) {
                                auto row = line.toMap();
                                auto seconds = row["start"].toLongLong() / 1000;
                                auto speaker = row["speaker"].toString();
                                body +=
                                    QString("[%1:%2] %3%4%5  %6\n")
                                        .arg(seconds / 60)
                                        .arg(seconds % 60, 2, 10, QChar('0'))
                                        .arg(row["source"].toString(), speaker.isEmpty() ? QString() : " / " + speaker,
                                             row["gap"].toBool() ? " (gap)" : "", row["text"].toString())
                                        .toUtf8();
                            }
                            QFile file(files.first().toLocalFile());
                            if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly,
                                           QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
                                b->setStatus("Choose a new, writable file name for the export.");
                                return;
                            }
                            if (file.write(body) != body.size() || !file.flush()) {
                                file.remove();
                                b->setStatus("Transcript export failed.");
                                return;
                            }
                            b->setStatus("Exported an unencrypted transcript.");
                        });
}
bool SpeechHistory::report(bool success)
{
    if (success) {
        b->tracker_.refresh();
        emit changed();
    } else
        b->setStatus("Could not update this transcript. Check storage and reopen the interview.");
    return success;
}
bool SpeechHistory::correct(qint64 id, qint64 segment, const QString &text, const QString &speaker)
{
    return report(editable(id) && store_.correct(b->profileId_, id, segment, text, speaker));
}
bool SpeechHistory::retain(qint64 id, int days)
{
    return report(editable(id) && store_.retain(b->profileId_, id, days));
}
bool SpeechHistory::remove(qint64 id) { return report(editable(id) && store_.remove(b->profileId_, id)); }
} // namespace ic
