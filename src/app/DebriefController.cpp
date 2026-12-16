#include "app/DebriefController.h"
#include "app/Backend.h"
#include <QDateTime>

namespace ic
{
DebriefController::DebriefController(Backend *owner) : QObject(owner), b(owner) {}
TrackerStore &DebriefController::store()
{
    return b->tracker_.store_;
}
void DebriefController::initialize()
{
    connect(&b->tracker_, &OpportunityTracker::changed, this,
            [this]
            {
                if (meeting_ && !reload())
                    close();
            });
    connect(b->history(), &SpeechHistory::expired, this,
            [this]
            {
                if (meeting_ && input_.expires && input_.expires <= QDateTime::currentSecsSinceEpoch())
                    close();
            });
    connect(&b->chatgpt_, &ChatGptAuth::accountChanged, this,
            [this]
            {
                if ((cloud_ || !preview_.isEmpty()) && b->chatgpt_.account().subject != subject_)
                    cancel();
            });
}
bool DebriefController::current() const
{
    return meeting_ && profile_ == b->profileId_ && app_ == b->tracker_.app_ && !b->sessionOpen() &&
           !b->history()->finishing() && (!input_.expires || input_.expires > QDateTime::currentSecsSinceEpoch());
}
bool DebriefController::open(qint64 id)
{
    close();
    if (b->sessionOpen() || b->history()->finishing())
        return false;
    b->flushCallNotes();
    meeting_ = id;
    profile_ = b->profileId_;
    app_ = b->tracker_.app_;
    if (reload())
        return true;
    close();
    return false;
}
bool DebriefController::reload()
{
    if (!current())
        return false;
    try
    {
        const auto input = store().evidence(profile_, app_, meeting_);
        if (input_.revision != input.revision && !input_.revision.isEmpty())
            stop("Sources changed. Review them again before generating.");
        input_ = input;
        auto next = store().debrief(profile_, app_, meeting_, input_);
        next["sources"] = input_.lines;
        if (next != view_)
        {
            view_ = next;
            emit viewChanged();
        }
        emit changed();
        return true;
    }
    catch (const TrackerError &e)
    {
        b->setStatus(e.message);
        return false;
    }
}
void DebriefController::stop(const QString &message)
{
    ++generation_;
    busy_ = false;
    status_ = message;
    preview_.clear();
    sections_.clear();
    parts_.clear();
    if (cloud_)
        b->chatgpt_.cancelDebrief();
    local_.cancel();
    cloud_ = false;
    emit changed();
}
void DebriefController::cancel()
{
    stop(busy_ ? "Review canceled. Saved work is unchanged." : QString());
}
void DebriefController::close()
{
    if (!meeting_)
        return;
    meeting_ = profile_ = app_ = 0;
    input_ = {};
    view_.clear();
    emit viewChanged();
    stop({});
}
bool DebriefController::ready()
{
    if (busy_ || !current() || !reload())
        return false;
    if (!input_.lines.isEmpty())
        return true;
    stop("Add an interview note or save a transcript first.");
    return false;
}
void DebriefController::local()
{
    if (!preview_.isEmpty() || !ready())
        return;
    const auto url = b->preference("ollama.baseUrl", "http://127.0.0.1:11434");
    if (!local_.restrictToLocal(url))
    {
        stop("Use a loopback Ollama server for private review. No evidence was sent.");
        return;
    }
    model_ = b->preference("ollama.preparationModel");
    busy_ = true;
    status_ = "Checking installed Ollama models…";
    emit changed();
    const auto serial = ++generation_;
    local_.listModels(
        [this, serial](const QVector<OllamaModel> &models, const QString &)
        {
            if (serial != generation_ || !current())
                return;
            for (const auto &m : models)
            {
                if (m.remote || m.name.contains("cloud", Qt::CaseInsensitive) ||
                    m.name.contains("embed", Qt::CaseInsensitive) || m.sizeBytes <= 0 ||
                    (!model_.isEmpty() && m.name != model_))
                    continue;
                model_ = m.name;
                begin(false);
                return;
            }
            stop("No matching local model. Start Ollama and select an installed preparation model in Settings. "
                 "Nothing was sent to the cloud.");
        });
}
void DebriefController::previewCloud()
{
    if (!ready())
        return;
    auto account = b->chatgpt_.account();
    subject_ = account.subject;
    model_ = b->preference("chatgpt.model");
    if (!account.signedIn || subject_.isEmpty() || !account.inferenceAllowed || model_.isEmpty())
    {
        stop("Sign in and select a ChatGPT model in Settings first. No text was sent.");
        return;
    }
    preview_ = input_.preview();
    status_ = QString("ChatGPT · %1 · %2").arg(model_, account.email);
    emit changed();
}
void DebriefController::approveCloud()
{
    if (!ready() || preview_.isEmpty())
        return;
    if (b->chatgpt_.account().subject != subject_ || b->preference("chatgpt.model") != model_ ||
        preview_ != input_.preview())
    {
        stop("Account, model or sources changed. Preview this call again.");
        return;
    }
    preview_.clear();
    begin(true);
}
void DebriefController::begin(bool cloud)
{
    cloud_ = cloud;
    busy_ = true;
    parts_.clear();
    sections_ = input_.sections();
    next(++generation_);
}
void DebriefController::next(int serial)
{
    if (serial != generation_)
        return;
    if (!current() ||
        (cloud_ && (b->chatgpt_.account().subject != subject_ || b->preference("chatgpt.model") != model_)))
    {
        cancel();
        return;
    }
    if (parts_.size() == sections_.size())
    {
        finish();
        return;
    }
    const auto section = sections_.at(parts_.size());
    const auto prompt = input_.prompt(section);
    const auto instructions = DebriefInput::instructions(input_.complete);
    status_ = QString("%1 · %2 · Reviewing section %3 of %4…")
                  .arg(cloud_ ? "ChatGPT" : "Local Ollama", model_)
                  .arg(parts_.size() + 1)
                  .arg(sections_.size());
    emit changed();
    auto done = [this, serial, section](bool ok, const QString &output, const QString &)
    {
        if (serial != generation_)
            return;
        if (!ok || !current())
        {
            stop("Review failed or the interview changed. Your previous debrief is unchanged.");
            return;
        }
        bool valid = false;
        auto part = input_.parse(section, output, &valid);
        if (!valid)
        {
            stop("The model returned an unreadable review. Try again or choose another model.");
            return;
        }
        parts_.append(part);
        QTimer::singleShot(0, this, [this, serial] { next(serial); });
    };
    if (cloud_)
    {
        b->chatgpt_.infer(model_, instructions, prompt, {}, done, ChatGptAuth::InferenceMode::Debrief,
                          [this, serial]
                          {
                              return serial == generation_ && current() && cloud_ &&
                                     b->chatgpt_.account().subject == subject_ &&
                                     b->preference("chatgpt.model") == model_;
                          });
    }
    else
    {
        local_.chat(model_, instructions, prompt, true, {}, done, DebriefInput::schema(), 1200, 0.1);
    }
}
void DebriefController::finish()
{
    auto draft = input_.merge(parts_);
    if (draft["items"].toList().isEmpty() && draft["tasks"].toList().isEmpty() && !draft["unclear"].toInt())
    {
        stop("No supported highlights found. Previous work is unchanged.");
        return;
    }
    draft["model"] = (cloud_ ? QString("ChatGPT · ") : QString("Local · ")) + model_;
    try
    {
        store().saveDebrief(profile_, app_, meeting_, draft);
        stop("Debrief saved on this device.");
        reload();
    }
    catch (const TrackerError &e)
    {
        stop(e.message);
    }
}
bool DebriefController::review(const QString &action, const QVariantMap &fields)
{
    if (busy_ || !current())
        return false;
    try
    {
        store().reviewDebrief(profile_, app_, meeting_, action, fields);
        status_ = action == "accept"    ? "Task added to Follow-ups."
                  : action == "dismiss" ? "Suggestion dismissed."
                                        : "Takeaway saved.";
        b->tracker_.refresh();
        return true;
    }
    catch (const TrackerError &e)
    {
        status_ = e.message;
        emit changed();
        return false;
    }
}
bool DebriefController::updateTask(qint64 meeting, const QString &key, const QString &action)
{
    if (b->sessionOpen() || (action != "complete" && action != "skip" && action != "snooze"))
        return false;
    return b->tracker_.run(
        [&] { store().reviewDebrief(b->profileId_, b->tracker_.app_, meeting, action, {{"key", key}}); });
}
} // namespace ic
