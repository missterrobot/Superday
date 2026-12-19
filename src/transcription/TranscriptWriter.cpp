#include "transcription/TranscriptWriter.h"
#include "transcription/TranscriptReconciler.h"
#include "audio/AudioConvert.h"
#include "audio/WhisperEngine.h"
#include "persistence/TranscriptStore.h"
#include <QSqlQuery>
#include <QUuid>
#include <array>

namespace ic
{
namespace
{
// Includes both sources, queued earlier calls and a per-packet allowance for bookkeeping.
enum Kind { Audio, Final, Gap };
struct Packet {
    Kind kind = Audio;
    int source = 0;
    qint64 first = 0, last = 0;
    QByteArray pcm;
    QString text;
    bool endpoint = true;
};
struct Frame {
    QByteArray pcm;
    qint64 sample, from, to;
    bool voice;
    qint64 cost() const { return pcm.size() + 128; }
};
using Frames = std::deque<Frame>;
} // namespace
struct CaptureQueue {
    // Single producer/single consumer. Never wait for a disk write or for queue capacity.
    std::array<Packet, 1024> packets;
    std::atomic<unsigned> written{0}, read{0};
    std::atomic<qint64> duration{-1};
    std::atomic<qint64> dropped{-1};
    qint64 id;
    bool both;
    bool computerOutput;
    QString model;
    bool push(Packet packet)
    {
        const auto w = written.load(std::memory_order_relaxed);
        if (w - read.load(std::memory_order_acquire) >= packets.size()) {
            if (dropped < 0)
                dropped = packet.kind == Audio ? packet.last : 0;
            return false;
        }
        packets[w % packets.size()] = std::move(packet);
        written.store(w + 1, std::memory_order_release);
        return true;
    }
    bool pop(Packet &packet)
    {
        auto r = read.load(std::memory_order_relaxed);
        if (r == written.load(std::memory_order_acquire))
            return false;
        packet = std::move(packets[r % packets.size()]);
        read.store(r + 1, std::memory_order_release);
        return true;
    }
};

namespace
{
struct Job {
    std::shared_ptr<CaptureQueue> queue;
    Frames tracks[2];
    qint64 last[2] = {-1, -1}, lastVoice[2] = {-1, -1};
    bool speech[2] = {}, partial = false, failed = false, warned = false, drained = false;
    qint64 lost[2] = {-1, -1};
    QString overlap;
    void save(TranscriptStore &db, int side, qint64 start, qint64 end, const QString &text, bool gap)
    {
        partial |= gap;
        const int source = side == 0 && queue->computerOutput ? TranscriptStore::Computer : side;
        if (!db.append(queue->id, source, start, end, text, gap))
            failed = true;
    }
    void receive(TranscriptStore &db, const Packet &p, qint64 &bytes, qint64 limit)
    {
        auto &frames = tracks[p.source];
        if (p.kind == Gap) {
            if (p.source == 0)
                overlap.clear();
            last[p.source] = -1;
            save(db, p.source, p.first, p.last, p.text, true);
            return;
        }
        if (p.kind == Final) {
            // A long question shares up to one second between frozen windows.
            // A remote completion can arrive out of order. Match only frames in its own range.
            auto begin = std::upper_bound(frames.begin(), frames.end(), p.first,
                                          [](qint64 n, const Frame &f) { return n < f.sample; });
            auto end = begin;
            while (end != frames.end() && end->sample <= p.last)
                ++end;
            if (begin == end)
                return;
            auto spoken = std::find_if(begin, end, [](const Frame &f) { return f.voice; });
            if (spoken != end) {
                auto tail = end;
                do {
                    --tail;
                } while (tail != spoken && !tail->voice);
                QString text = p.text.trimmed();
                if (!overlap.isEmpty()) {
                    auto joined = TranscriptReconciler::stitch(overlap, text);
                    // A shared boundary can have different punctuation on the second pass.
                    text = joined.simplified().section(' ', overlap.simplified().count(' ') + 1);
                }
                overlap = p.endpoint ? QString() : p.text.trimmed();
                if (!text.isEmpty())
                    save(db, 0, spoken->from, tail->to, text, false);
            }
            if (!failed) {
                for (auto i = begin; i != end; ++i)
                    bytes -= i->cost();
                frames.erase(begin, end);
            }
            return;
        }
        const int side = p.source;
        auto from = qMax<qint64>(0, p.last - p.pcm.size() / 32);
        if (last[side] >= 0 && from - last[side] > 1500)
            save(db, side, last[side], from, "No audio packets received", true);
        last[side] = p.last;
        const bool voice = !AudioConvert::isSilence(p.pcm);
        speech[side] |= voice;
        // Leading and long silent stretches need no post-call model work.
        if (voice)
            lastVoice[side] = p.last;
        if (!voice && (frames.empty() || p.last - lastVoice[side] > 750))
            return;
        if (bytes + p.pcm.size() + 128 > limit) {
            if (lost[side] < 0)
                lost[side] = from;
            partial = true;
            return;
        }
        if (lost[side] >= 0) {
            save(db, side, lost[side], from, "Audio buffer full", true);
            lost[side] = -1;
        }
        frames.push_back({p.pcm, p.first, from, p.last, voice});
        bytes += frames.back().cost();
    }
    void release(int side, qint64 &bytes)
    {
        auto &frames = tracks[side];
        bytes -= frames.front().cost();
        frames.pop_front();
    }
    // Return after one short CPU chunk so a new live session always wins.
    void decode(TranscriptStore &db, WhisperEngine &cpu, int side, qint64 &bytes, const std::atomic_bool &interrupt)
    {
        auto &frames = tracks[side];
        while (!frames.empty() && !frames.front().voice)
            release(side, bytes);
        if (frames.empty() || interrupt)
            return;
        QByteArray pcm;
        const auto start = frames.front().from;
        qint64 end = start;
        int count = 0;
        for (const auto &frame : frames) {
            if (frame.from - end > 750 || pcm.size() >= 20 * 32000)
                break;
            pcm += frame.pcm;
            ++count;
            if (frame.voice)
                end = frame.to;
            if (frame.to - end >= 700)
                break;
        }
        if (interrupt)
            return;
        QString error, text;
        if (cpu.load(queue->model, &error, false) && !interrupt) {
            QVector<float> samples(qMax<qsizetype>(16000, pcm.size() / 2), 0.f);
            const auto *data = reinterpret_cast<const qint16 *>(pcm.constData());
            for (qsizetype n = 0; n < pcm.size() / 2; ++n)
                samples[n] = data[n] / 32768.f;
            text = cpu.transcribe(samples, {}, &error, nullptr, &interrupt);
        }
        if (interrupt)
            return;
        if (text.isEmpty() || !error.isEmpty())
            save(db, side, start, end, "Local transcription unavailable or speech unclear", true);
        else
            save(db, side, start, end, text, false);
        while (count-- > 0)
            release(side, bytes);
    }
};
} // namespace
TranscriptWriter::TranscriptWriter(const QString &path, const InterviewVault &key, QObject *parent, qint64 budgetBytes)
    : QThread(parent), path_(path), budget_(budgetBytes), key_(key)
{
}
TranscriptWriter::~TranscriptWriter() { shutdown(); }
void TranscriptWriter::live(bool active) { interrupt_ = active; }
void TranscriptWriter::begin(qint64 id, bool both, const QString &model, bool computerOutput)
{
    current_ = std::make_shared<CaptureQueue>();
    current_->id = id;
    current_->both = both;
    current_->computerOutput = computerOutput;
    current_->model = model;
    {
        QMutexLocker lock(&mutex_);
        incoming_.push_back(current_);
    }
    if (!isRunning())
        start(QThread::LowPriority);
}
bool TranscriptWriter::audio(int source, const QByteArray &pcm, qint64 endSample, qint64 ms)
{
    return current_ && (source == 0 || (source == 1 && current_->both)) && !pcm.isEmpty() &&
           current_->push({Audio, source, endSample, ms, pcm, {}});
}
bool TranscriptWriter::finalText(qint64 start, qint64 end, const QString &text, bool endpoint)
{
    return current_ && current_->push({Final, 0, start, end, {}, text, endpoint});
}
bool TranscriptWriter::gap(int side, qint64 start, qint64 end, const QString &reason)
{
    return current_ && side >= 0 && side <= int(current_->both) && current_->push({Gap, side, start, end, {}, reason});
}
void TranscriptWriter::end(qint64 ms)
{
    if (current_)
        current_->duration = ms;
    current_.reset();
}
void TranscriptWriter::shutdown()
{
    if (!isRunning())
        return;
    closing_ = true;
    interrupt_ = true;
    wait();
}
void TranscriptWriter::run()
{
    const auto connection = QUuid::createUuid().toString();
    {
        auto sql = QSqlDatabase::addDatabase("QSQLITE", connection);
        sql.setDatabaseName(path_);
        sql.setConnectOptions("QSQLITE_BUSY_TIMEOUT=350");
        if (sql.open()) {
            QSqlQuery q(sql);
            q.exec("PRAGMA foreign_keys=ON");
            q.exec("PRAGMA secure_delete=ON");
        }
        TranscriptStore db(sql, key_);
        WhisperEngine cpu;
        std::deque<Job> jobs;
        qint64 bytes = 0;
        for (;;) {
            {
                QMutexLocker lock(&mutex_);
                while (!incoming_.empty()) {
                    jobs.push_back(Job{incoming_.front()});
                    incoming_.pop_front();
                }
            }
            for (auto it = jobs.begin(); it != jobs.end();) {
                auto &job = *it;
                auto &q = *job.queue;
                const auto duration = q.duration.load();
                Packet packet;
                while (q.pop(packet))
                    job.receive(db, packet, bytes, budget_);
                if (q.dropped >= 0 || job.lost[0] >= 0 || job.lost[1] >= 0 || job.failed) {
                    job.partial = true;
                    if (!job.warned)
                        emit warning(q.id, job.failed ? "Transcript write failed. Check storage."
                                                      : "Transcript buffer full. Some speech is missing.");
                    job.warned = true;
                }
                if (duration < 0 && !closing_) {
                    ++it;
                    continue;
                }
                const auto stop = qMax<qint64>(0, duration);
                if (!job.drained) {
                    job.drained = true;
                    for (int side = 0; side <= int(q.both); ++side) {
                        if (job.lost[side] >= 0)
                            job.save(db, side, job.lost[side], stop, "Audio buffer full", true);
                        if (!job.speech[side])
                            job.save(db, side, 0, stop, "No speech detected on this source", true);
                    }
                    if (q.dropped >= 0)
                        job.save(db, 0, qMin(stop, q.dropped.load()), stop,
                                 "Writer fell behind. Coverage is incomplete.", true);
                }
                if (closing_ || job.failed) {
                    for (int side = 0; side < 2; ++side) {
                        auto &frames = job.tracks[side];
                        if (!frames.empty())
                            job.save(db, side, frames.front().from, qMax(stop, frames.back().to),
                                     "Unfinished audio discarded", true);
                        while (!frames.empty())
                            job.release(side, bytes);
                    }
                }
                // A final window may leave silence in the queue. Never wake a model for it.
                for (int side = 0; side < 2; ++side)
                    while (!job.tracks[side].empty() && !job.tracks[side].front().voice)
                        job.release(side, bytes);
                if (job.tracks[0].empty() && job.tracks[1].empty()) {
                    bool ok = db.finish(q.id, job.partial || job.failed, stop);
                    emit completed(q.id, ok && !job.failed);
                    it = jobs.erase(it);
                } else
                    ++it;
            }
            if (closing_ && jobs.empty()) {
                QMutexLocker lock(&mutex_);
                if (incoming_.empty())
                    break;
            }
            if (!interrupt_ && !jobs.empty() && jobs.front().drained) {
                auto &job = jobs.front();
                job.decode(db, cpu, job.tracks[0].empty() ? 1 : 0, bytes, interrupt_);
            } else {
                if (jobs.empty() && cpu.loaded())
                    cpu.unload();
                msleep(jobs.empty() ? 80 : 15);
            }
        }
        sql.close();
    }
    QSqlDatabase::removeDatabase(connection);
}
} // namespace ic
