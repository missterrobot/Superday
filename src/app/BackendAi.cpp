#include "app/Backend.h"

#include "audio/AudioConvert.h"
#include "example/ExampleInterview.h"
#include "platform/common/PlatformInfo.h"
#include "security/CredentialStore.h"
#include "transcription/TranscriptReconciler.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <utility>

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QtConcurrent>

namespace ic {
namespace {

constexpr int kWhisperSampleRate = 16000;
constexpr int kRecoveryEchoSamples = kWhisperSampleRate * 5 / 2;

QJsonObject extractJsonObject(QString text)
{
    const int start = text.indexOf(QLatin1Char('{'));
    const int end = text.lastIndexOf(QLatin1Char('}'));
    if (start < 0 || end <= start)
        return {};
    return QJsonDocument::fromJson(text.mid(start, end - start + 1).toUtf8()).object();
}

}  // namespace

QString Backend::retrievalMode() const
{
    const QString mode = preference(QStringLiteral("ai.embeddings"), QStringLiteral("lexical"));
    if (mode == QStringLiteral("ollama"))
        return QStringLiteral("Ollama embeddings when a model is selected; lexical matching remains available.");
    if (mode == QStringLiteral("openai"))
        return QStringLiteral("OpenAI embeddings when a key is set; lexical matching remains available.");
    return QStringLiteral("Lexical matching. Semantic embeddings are not active.");
}

bool Backend::providerReady(const QString &purpose, QString *message) const
{
    const QString key = purpose == QStringLiteral("refinement") ? QStringLiteral("ai.refinement")
                                                               : QStringLiteral("ai.preparation");
    const QString provider = preference(key, purpose == QStringLiteral("refinement") ? QStringLiteral("off")
                                                                                     : QStringLiteral("openai"));
    if (provider == QStringLiteral("off") || provider == QStringLiteral("none")) {
        if (message)
            *message = purpose == QStringLiteral("refinement")
                           ? QStringLiteral("Choose a live answer provider in Settings → Model selection.")
                           : QStringLiteral("Choose a provider before generating preparation.");
        return false;
    }
    if (provider == QStringLiteral("ollama")) {
        const QString model = preference(purpose == QStringLiteral("refinement") ? QStringLiteral("ollama.refinementModel")
                                                                                : QStringLiteral("ollama.preparationModel"));
        if (model.isEmpty()) {
            if (message) {
                *message = purpose == QStringLiteral("refinement")
                               ? QStringLiteral("Refinement is set to Ollama, and no chat model is selected. Prepared answers still work.")
                               : QStringLiteral("Preparation is set to Ollama, and no chat model is selected. Retrieval does not need one.");
            }
            return false;
        }
        return true;
    }
    if (provider == QStringLiteral("chatgpt")) {
        if (!chatgpt_.account().inferenceAllowed) {
            if (message)
                *message = QStringLiteral("ChatGPT plan inference is not granted.");
            return false;
        }
        return true;
    }
    if (!ai_.hasApiKey()) {
        if (message)
            *message = QStringLiteral("Add an OpenAI API key, or switch this task to ChatGPT or Ollama.");
        return false;
    }
    return true;
}

void Backend::dispatchText(const QString &purpose, const QString &modelHint, const QString &instructions,
                           const QString &input, const QJsonObject &schema, int maxTokens,
                           const std::function<void(CompletionResult)> &done,
                           const std::function<void(const QString &)> &onChunk, int numPredict,
                           double temperature, QPointer<QNetworkReply> *localRequest)
{
    const QString key = purpose == QStringLiteral("refinement") ? QStringLiteral("ai.refinement")
                                                               : QStringLiteral("ai.preparation");
    const QString provider = preference(key, QStringLiteral("openai"));
    if (provider == QStringLiteral("ollama")) {
        const QString model = preference(purpose == QStringLiteral("refinement") ? QStringLiteral("ollama.refinementModel")
                                                                                : QStringLiteral("ollama.preparationModel"));
        QJsonObject ollamaSchema = schema.value(QStringLiteral("schema")).toObject();
        if (ollamaSchema.isEmpty())
            ollamaSchema = schema;
        const bool plain = purpose == QStringLiteral("refinement") && schema.isEmpty();
        auto *reply = ollama_.chat(model, plain ? instructions : instructions + QStringLiteral("\nReturn one JSON object and no other text."), input, !plain,
                     onChunk, [done, model, plain](bool ok, const QString &text, const QString &error) {
                         CompletionResult result;
                         const auto obj = plain ? QJsonObject{} : extractJsonObject(text);
                         result.ok = ok && (plain ? !text.trimmed().isEmpty() : !obj.isEmpty());
                         result.model = model;
                         if (result.ok)
                             result.text = plain ? text.trimmed() : QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
                         else if (!error.isEmpty())
                             result.error = error;
                         else if (text.isEmpty())
                             result.error = QStringLiteral("Ollama returned an empty response.");
                         else
                             result.error = QStringLiteral("Ollama returned %1 characters that were not a JSON object.").arg(text.size());
                         done(result);
                     }, ollamaSchema, numPredict > 0 ? numPredict : 4096, temperature);
        if (localRequest)
            *localRequest = reply;
        return;
    }
    if (provider == QStringLiteral("chatgpt")) {
        const QString model = preference(QStringLiteral("chatgpt.model"));
        if (model.isEmpty()) {
            CompletionResult result;
            result.error = QStringLiteral("Choose a ChatGPT model first.");
            done(result);
            return;
        }
        const bool structured = !schema.isEmpty();
        const auto mode = purpose == QStringLiteral("refinement") ? ChatGptAuth::InferenceMode::Live
                                                                  : ChatGptAuth::InferenceMode::Standard;
        chatgpt_.infer(model, structured ? instructions + QStringLiteral("\nReturn one JSON object and no other text.")
                                        : instructions,
                       input, onChunk, [done, model, structured](bool ok, const QString &text, const QString &error) {
                           CompletionResult result;
                           const auto obj = structured && ok ? extractJsonObject(text) : QJsonObject{};
                           result.ok = ok && (structured ? !obj.isEmpty() : !text.trimmed().isEmpty());
                           result.text = result.ok && structured
                               ? QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) : text;
                           if (!result.ok)
                               result.error = error.isEmpty() ? QStringLiteral("ChatGPT did not return a usable answer.") : error;
                           result.model = model;
                           done(result);
                       }, mode, [this, mode, model, check = checkingQuestion_, serial = questionCheckSerial_,
                                 refinement = refinementSerial_] {
                           if (mode != ChatGptAuth::InferenceMode::Live)
                               return true;
                           return preference(QStringLiteral("chatgpt.model")) == model
                               && preference(QStringLiteral("ai.refinement")) == QStringLiteral("chatgpt")
                               && (check ? checkingQuestion_ && questionCheckSerial_ == serial
                                         : refinementSerial_ == refinement);
                       });
        return;
    }
    Q_UNUSED(maxTokens);
    ai_.complete(modelHint, instructions, input, schema, maxTokens, done);
}

void Backend::loadExampleInterview()
{
    if (!canChangeWorkspace())
        return;
    const QString dir = account_.workspace() + QStringLiteral("/examples");
    const auto loaded = ic::loadExampleInterview(*db_, dir);
    if (!loaded.ok) {
        setStatus(loaded.message);
        return;
    }
    setProfileId(loaded.profileId);
    setJobId(loaded.jobId);
    setActiveResume(loaded.resumeId);
    preparationId_ = loaded.preparationId;
    resolvePreparation();
    if (preparationId_ == 0)
        preparationId_ = loaded.preparationId;
    reloadQuestions();
    rememberWorkspace();
    emit dataChanged();
    setPage(QStringLiteral("talk"));
    setStatus(loaded.message + QStringLiteral(" %1 questions are ready.").arg(retriever_.size()));
}

void Backend::applyAiPreset(const QString &preset)
{
    db_->setPreference(QStringLiteral("ai.preset"), preset);
    if (preset == QStringLiteral("hybrid")) {
        db_->setPreference(QStringLiteral("ai.preparation"), QStringLiteral("chatgpt"));
        db_->setPreference(QStringLiteral("ai.refinement"), QStringLiteral("chatgpt"));
        db_->setPreference(QStringLiteral("ai.transcription"), QStringLiteral("whisper"));
        db_->setPreference(QStringLiteral("ai.embeddings"), QStringLiteral("lexical"));
    } else if (preset == QStringLiteral("local")) {
        db_->setPreference(QStringLiteral("ai.preparation"), QStringLiteral("ollama"));
        db_->setPreference(QStringLiteral("ai.refinement"), QStringLiteral("ollama"));
        db_->setPreference(QStringLiteral("ai.transcription"), QStringLiteral("whisper"));
        db_->setPreference(QStringLiteral("ai.embeddings"), QStringLiteral("ollama"));
    } else if (preset == QStringLiteral("prepared")) {
        db_->setPreference(QStringLiteral("ai.preparation"), QStringLiteral("none"));
        db_->setPreference(QStringLiteral("ai.refinement"), QStringLiteral("off"));
        db_->setPreference(QStringLiteral("ai.transcription"), QStringLiteral("whisper"));
        db_->setPreference(QStringLiteral("ai.embeddings"), QStringLiteral("lexical"));
    } else if (preset == QStringLiteral("openai")) {
        db_->setPreference(QStringLiteral("ai.preparation"), QStringLiteral("openai"));
        db_->setPreference(QStringLiteral("ai.refinement"), QStringLiteral("openai"));
        db_->setPreference(QStringLiteral("ai.transcription"), QStringLiteral("openai"));
        db_->setPreference(QStringLiteral("ai.embeddings"), QStringLiteral("lexical"));
    }
    refreshTranscriptionProvider();
    if (preset != QStringLiteral("custom"))
        indexQuestionMeanings();
    emit settingsChanged();
    setStatus(QStringLiteral("Mode updated."));
}

void Backend::signInWithChatGpt()
{
    chatgptStatus_ = QStringLiteral("Waiting for ChatGPT authorization in your browser…");
    setStatus(chatgptStatus_);
    emit settingsChanged();
    chatgpt_.startSignIn();
}

void Backend::disconnectChatGpt()
{
    chatgpt_.disconnectAccount();
    setStatus(QStringLiteral("ChatGPT account disconnected."));
}

void Backend::testChatGptInference()
{
    const QString model = preference(QStringLiteral("chatgpt.model"));
    chatgpt_.infer(model, QStringLiteral("Reply with exactly the word pong."), QStringLiteral("ping"), {},
                   [this](bool ok, const QString &text, const QString &error) {
                       chatgptStatus_ = ok ? QStringLiteral("ChatGPT inference returned: %1").arg(text.left(80)) : error;
                       setStatus(chatgptStatus_);
                       emit settingsChanged();
                   });
}

bool Backend::chatgptSessionOnly() const
{
    return chatgptSignedIn() && CredentialStore::namedSessionOnly(account_.credential("chatgpt"));
}

QVariantList Backend::chatgptModels() const
{
    if (!chatgptReady())
        return {};
    const auto saved = preference("chatgpt.model");
    const auto automatic = chatgptModels_.isEmpty() ? saved : ChatGptAuth::quickModel(chatgptModels_);
    QString label = automatic;
    QVariantList choices;
    for (const auto &[slug, name] : chatgptModels_) {
        if (slug == automatic)
            label = name;
        choices.append(QVariantMap{{"slug", slug}, {"name", name}});
    }
    if (choices.isEmpty() && !saved.isEmpty() && !chatgptManualModel().isEmpty())
        choices.append(QVariantMap{{"slug", saved}, {"name", saved}});
    choices.prepend(QVariantMap{{"slug", QStringLiteral("")}, {"name", label.isEmpty()
        ? QStringLiteral("Automatic · Quick replies") : QStringLiteral("Automatic · %1").arg(label)}});
    return choices;
}

void Backend::selectChatGptModel(const QString &slug)
{
    if (!chatgptReady() || chatgptModels_.isEmpty())
        return;
    if (!slug.isEmpty() && std::none_of(chatgptModels_.cbegin(), chatgptModels_.cend(),
                                        [&](const auto &item) { return item.first == slug; }))
        return;
    // The old preference held both manual and first-listed defaults. Keep the
    // resolved ID for all inference paths and store explicit overrides separately.
    // user_preferences.value is NOT NULL. A null QString would leave the old
    // override in place when changing the picker back to Automatic.
    const QString overrideId = slug.isEmpty() ? QStringLiteral("") : slug;
    const QString resolved = overrideId.isEmpty() ? ChatGptAuth::quickModel(chatgptModels_) : overrideId;
    if (!db_->setPreference("chatgpt.manualModel", overrideId) || !db_->setPreference("chatgpt.model", resolved))
        setStatus(QStringLiteral("Could not save the ChatGPT model selection."));
    emit settingsChanged();
}

void Backend::refreshChatGptModels()
{
    if (!chatgptReady() || chatgptRefreshing_)
        return;
    chatgptRefreshing_ = true;
    const int request = ++modelRequest_;
    emit settingsChanged();
    chatgpt_.listModels([this, request](const ChatGptAuth::Models &models, const QString &error) {
        if (request != modelRequest_)
            return;
        chatgptRefreshing_ = false;
        if (!error.isEmpty()) {
            chatgptStatus_ = error;
            emit settingsChanged();
        } else {
            chatgptModels_ = models;
            const auto manual = chatgptManualModel();
            const bool unavailable = !manual.isEmpty() && std::none_of(models.cbegin(), models.cend(),
                [&](const auto &item) { return item.first == manual; });
            chatgptStatus_ = unavailable ? QStringLiteral("Previous model unavailable. Using automatic selection.")
                                         : QStringLiteral("Signed in. Plan inference is granted.");
            selectChatGptModel(unavailable ? QString() : manual);
        }
    });
}

void Backend::detectOllama()
{
    const bool installed = hasLocalOllama();
    if (installed != localOllama_) {
        localOllama_ = installed;
        emit settingsChanged();
    }
    ollama_.setBaseUrl(preference(QStringLiteral("ollama.baseUrl"), QStringLiteral("http://127.0.0.1:11434")));
    ollama_.probe([this](OllamaProbe probe) {
        ollamaReachable_ = probe.reachable;
        if (!probe.reachable) {
            ollamaStatus_ = probe.error;
        } else if (probe.modelCount == 0) {
            ollamaStatus_ = QStringLiteral("Ollama %1 is reachable and has no installed models.").arg(probe.version);
        } else {
            ollamaStatus_ = QStringLiteral("Ollama %1 is reachable with %2 models%3.")
                                .arg(probe.version)
                                .arg(probe.modelCount)
                                .arg(probe.loopback ? QString() : QStringLiteral(". This server is not on this computer."));
        }
        emit settingsChanged();
        if (probe.reachable)
            refreshOllamaModels(false);
    });
}

void Backend::assignOllamaModels(const QVector<OllamaModel> &models)
{
    auto embeddingOnly = [](const OllamaModel &model) {
        const bool embedding = model.capabilities.contains(QStringLiteral("embedding"));
        const bool completion = model.capabilities.contains(QStringLiteral("completion"));
        if (embedding && !completion)
            return true;
        const QString name = model.name.toLower();
        return model.family.contains(QStringLiteral("nomic"), Qt::CaseInsensitive) || name.contains(QStringLiteral("embed"));
    };
    QString chat;
    QString embed;
    ollamaModels_.clear();
    for (const auto &model : models) {
        QString label = model.name;
        if (!model.parameterSize.isEmpty())
            label += QStringLiteral(" · ") + model.parameterSize;
        if (model.sizeBytes >= 1000000000)
            label += QStringLiteral(" · %1 GB").arg(model.sizeBytes / 1000000000.0, 0, 'f', 1);
        else if (model.sizeBytes > 0)
            label += QStringLiteral(" · %1 MB").arg(model.sizeBytes / 1000000.0, 0, 'f', 0);
        ollamaModels_.push_back(QVariantMap{
            {QStringLiteral("name"), model.name},
            {QStringLiteral("label"), label},
            {QStringLiteral("size"), model.sizeBytes},
            {QStringLiteral("parameterSize"), model.parameterSize},
            {QStringLiteral("quantization"), model.quantization},
            {QStringLiteral("embeddingOnly"), embeddingOnly(model)},
            {QStringLiteral("remote"), model.remote},
            {QStringLiteral("capabilities"), model.capabilities},
        });
        if (embed.isEmpty() && (model.capabilities.contains(QStringLiteral("embedding")) || embeddingOnly(model)))
            embed = model.name;
        if (chat.isEmpty() && !embeddingOnly(model))
            chat = model.name;
    }
    const auto known = [&](const QString &name) {
        for (const auto &model : models) {
            if (model.name == name)
                return true;
        }
        return false;
    };
    const auto embeddingName = [&](const QString &name) {
        for (const auto &model : models) {
            if (model.name == name)
                return embeddingOnly(model);
        }
        return false;
    };
    if (!chat.isEmpty()) {
        const QString prep = preference(QStringLiteral("ollama.preparationModel"));
        const QString refine = preference(QStringLiteral("ollama.refinementModel"));
        if (prep.isEmpty() || !known(prep) || embeddingName(prep))
            db_->setPreference(QStringLiteral("ollama.preparationModel"), chat);
        if (refine.isEmpty() || !known(refine) || embeddingName(refine))
            db_->setPreference(QStringLiteral("ollama.refinementModel"), chat);
    }
    if (!embed.isEmpty() && preference(QStringLiteral("ollama.embeddingModel")).isEmpty())
        db_->setPreference(QStringLiteral("ollama.embeddingModel"), embed);
    ollamaStatus_ = chat.isEmpty() ? QStringLiteral("Install an answer model to generate replies.")
                                 : QStringLiteral("Answers · %1").arg(preference("ollama.preparationModel"));
    if (!embed.isEmpty())
        ollamaStatus_ += QStringLiteral("    Embeddings · %1").arg(preference("ollama.embeddingModel"));
}

void Backend::refreshOllamaModels(bool announce)
{
    ollama_.listModels([this, announce](const QVector<OllamaModel> &models, const QString &error) {
        ollamaReachable_ = error.isEmpty();
        if (!error.isEmpty()) {
            ollamaStatus_ = error;
            emit settingsChanged();
            return;
        }
        assignOllamaModels(models);
        if (announce)
            setStatus(ollamaStatus_);
        indexQuestionMeanings();
        emit settingsChanged();
    });
}

void Backend::testOllamaGeneration()
{
    const QString model = preference(QStringLiteral("ollama.preparationModel"));
    ollama_.chat(model, QStringLiteral("Reply with exactly the word pong."), QStringLiteral("ping"), false, {},
                 [this](bool ok, const QString &text, const QString &error) {
                     setStatus(ok ? QStringLiteral("Ollama generation returned: %1").arg(text.left(80)) : error);
                 });
}

void Backend::testOllamaEmbedding()
{
    const QString model = preference(QStringLiteral("ollama.embeddingModel"));
    ollama_.embed(model, QStringLiteral("debt capacity"), [this](const QVector<float> &vector, const QString &error) {
        setStatus(error.isEmpty() ? QStringLiteral("Ollama embedding returned %1 dimensions.").arg(vector.size()) : error);
    });
}

QVariantList Backend::ollamaOffers() const
{
    struct Offer {
        const char *name;
        const char *parameters;
        const char *size;
        const char *role;
        const char *guide;
        const char *url;
    };
    const Offer catalog[] = {
        {"qwen2.5:3b", "3.1B", "1.9 GB", "chat", "recommended", "https://ollama.com/library/qwen2.5:3b"},
        {"qwen2.5:7b", "7B", "4.7 GB", "chat", "gpu", "https://ollama.com/library/qwen2.5:7b"},
        {"nomic-embed-text", "137M", "274 MB", "embed", "", "https://ollama.com/library/nomic-embed-text"},
    };
    const QString chatModel = preference(QStringLiteral("ollama.preparationModel"));
    const QString embedModel = preference(QStringLiteral("ollama.embeddingModel"));
    QVariantList out;
    for (const auto &offer : catalog) {
        const QString offerName = QString::fromLatin1(offer.name);
        bool installed = false;
        for (const auto &row : ollamaModels_) {
            const QString name = row.toMap().value(QStringLiteral("name")).toString();
            if (name == offerName || name.startsWith(offerName + QLatin1Char(':')))
                installed = true;
        }
        const QString selected = QLatin1String(offer.role) == QLatin1String("embed") ? embedModel : chatModel;
        const bool active = installed && (selected == offerName || selected.startsWith(offerName + QLatin1Char(':')));
        out.push_back(QVariantMap{
            {QStringLiteral("name"), offerName},
            {QStringLiteral("guide"), QString::fromLatin1(offer.guide)},
            {QStringLiteral("parameters"), QString::fromLatin1(offer.parameters)},
            {QStringLiteral("size"), QString::fromLatin1(offer.size)},
            {QStringLiteral("role"), QString::fromLatin1(offer.role)},
            {QStringLiteral("url"), QString::fromLatin1(offer.url)},
            {QStringLiteral("installed"), installed},
            {QStringLiteral("active"), active},
        });
    }
    return out;
}

void Backend::useOllamaOffer(const QString &name, const QString &role)
{
    QString resolved;
    for (const auto &row : ollamaModels_) {
        const QString installedName = row.toMap().value(QStringLiteral("name")).toString();
        if (installedName == name || installedName.startsWith(name + QLatin1Char(':')))
            resolved = installedName;
    }
    if (resolved.isEmpty()) {
        setStatus(QStringLiteral("Download %1 before switching to it.").arg(name));
        return;
    }
    if (role == QStringLiteral("embed")) {
        setPreference(QStringLiteral("ollama.embeddingModel"), resolved);
        setStatus(QStringLiteral("Embeddings now use %1.").arg(resolved));
    } else {
        setPreference(QStringLiteral("ollama.preparationModel"), resolved);
        setPreference(QStringLiteral("ollama.refinementModel"), resolved);
        setStatus(QStringLiteral("Answers now use %1.").arg(resolved));
    }
    refreshOllamaModels(false);
}

QVariantList Backend::whisperOffers() const
{
    struct Offer {
        const char *name;
        const char *parameters;
        qint64 bytes;
        const char *guide;
    };
    const Offer catalog[] = {
        {"tiny.en", "39M", 77704715, ""},
        {"base.en", "74M", WhisperEngine::knownBaseEnglishBytes(), "recommended"},
        {"small.en", "244M", 487614201, "gpu"},
    };
    const QString selected = preference(QStringLiteral("whisper.modelPath"));
    QVariantList out;
    for (const auto &offer : catalog) {
        const QString file = QStringLiteral("ggml-%1.bin").arg(QLatin1String(offer.name));
        const QString stored = WhisperEngine::modelDirectory() + QLatin1Char('/') + file;
        const QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) + QLatin1Char('/') + file;
        const bool active = selected.endsWith(file) && QFileInfo(selected).isFile();
        const bool installed = QFile::exists(stored) || QFile::exists(downloads) || active;
        const QString size = offer.bytes >= 1000000000
                                 ? QStringLiteral("%1 GB").arg(offer.bytes / 1000000000.0, 0, 'f', 2)
                                 : QStringLiteral("%1 MB").arg(offer.bytes / 1000000.0, 0, 'f', 1);
        out.push_back(QVariantMap{
            {QStringLiteral("name"), QString::fromLatin1(offer.name)},
            {QStringLiteral("guide"), QString::fromLatin1(offer.guide)},
            {QStringLiteral("parameters"), QString::fromLatin1(offer.parameters)},
            {QStringLiteral("bytes"), offer.bytes},
            {QStringLiteral("size"), size},
            {QStringLiteral("url"), QStringLiteral("https://huggingface.co/ggerganov/whisper.cpp/blob/main/%1").arg(file)},
            {QStringLiteral("installed"), installed},
            {QStringLiteral("selected"), active},
            {QStringLiteral("active"), active},
        });
    }
    return out;
}

void Backend::useWhisperOffer(const QString &name)
{
    const QString file = QStringLiteral("ggml-%1.bin").arg(name);
    const QString stored = WhisperEngine::modelDirectory() + QLatin1Char('/') + file;
    const QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) + QLatin1Char('/') + file;
    if (QFile::exists(stored))
        importWhisperModel(stored);
    else if (QFile::exists(downloads))
        importWhisperModel(downloads);
    else if (preference(QStringLiteral("whisper.modelPath")).endsWith(file))
        importWhisperModel(preference(QStringLiteral("whisper.modelPath")));
    else {
        setStatus(QStringLiteral("Download %1 first. The link is on this page.").arg(file));
        return;
    }
    loadWhisperModel();
}

QStringList Backend::activeModelDownloads() const
{
    QStringList keys;
    for (const auto &download : modelDownloads_)
        keys.append(download.key);
    return keys;
}

QVariantMap Backend::modelDownload() const
{
    if (!completedModelDownload_.isEmpty())
        return {{QStringLiteral("name"), completedModelDownload_}, {QStringLiteral("progress"), 1.0}};
    if (modelDownloads_.isEmpty())
        return {};
    const auto &download = modelDownloads_.last();
    return {{QStringLiteral("name"), download.name}, {QStringLiteral("progress"), download.progress},
            {QStringLiteral("perLayer"), download.perLayer}, {QStringLiteral("stage"), download.stage}};
}

bool Backend::beginModelDownload(const QString &key, const QString &name, bool perLayer)
{
    if (activeModelDownloads().contains(key))
        return false;
    completedModelDownload_.clear();
    modelDownloadCompletionTimer_.stop();
    modelDownloads_.append({key, name, perLayer, -1.0, {}});
    emit modelDownloadsChanged();
    return true;
}

void Backend::updateModelDownload(const QString &key, qint64 bytes, qint64 total, const QString &stage)
{
    const auto it = std::ranges::find(modelDownloads_, key, &ModelDownload::key);
    if (it == modelDownloads_.end())
        return;
    const double progress = total > 0 ? qBound(0.0, double(bytes) / double(total), 0.999) : -1.0;
    if (it->progress != progress || it->stage != stage) {
        it->progress = progress;
        it->stage = stage;
        emit modelDownloadsChanged();
    }
}

void Backend::finishModelDownload(const QString &key, bool success)
{
    const auto it = std::ranges::find(modelDownloads_, key, &ModelDownload::key);
    if (it == modelDownloads_.end())
        return;
    if (success && std::next(it) == modelDownloads_.end()) {
        completedModelDownload_ = it->name;
        modelDownloadCompletionTimer_.start();
    }
    modelDownloads_.erase(it);
    emit modelDownloadsChanged();
}

void Backend::pullOllamaModel(const QString &model)
{
    const QString key = QStringLiteral("ollama:") + model;
    if (model.trimmed().isEmpty() || !beginModelDownload(key, model, true))
        return;
    ollama_.pull(model, [this, key](const QString &status, qint64 completed, qint64 total) {
        updateModelDownload(key, completed, total, status);
    }, [this, key, model](bool ok, const QString &error) {
        finishModelDownload(key, ok);
        setStatus(ok ? QStringLiteral("Downloaded %1 through Ollama.").arg(model)
                     : QStringLiteral("Ollama download failed for %1: %2").arg(model, error));
        if (ok)
            refreshOllamaModels(false);
    });
}

QStringList Backend::whisperCatalog() const
{
    return WhisperEngine::catalog();
}

void Backend::downloadWhisperModel(const QString &name)
{
    if (!WhisperEngine::catalog().contains(name)) {
        setStatus(QStringLiteral("That name is not in the whisper.cpp model list."));
        return;
    }
    const QString key = QStringLiteral("whisper:") + name;
    if (!beginModelDownload(key, name, false))
        return;
    const QUrl url(QStringLiteral("https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-%1.bin").arg(name));
    const QString destination = WhisperEngine::modelDirectory() + QStringLiteral("/ggml-%1.bin").arg(name);
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Superday/0.1"));
    request.setTransferTimeout(0);
    auto *file = new QSaveFile(destination, this);
    if (!file->open(QIODevice::WriteOnly)) {
        setStatus(QStringLiteral("Failed to open %1 for download: %2").arg(destination, file->errorString()));
        delete file;
        finishModelDownload(key, false);
        return;
    }
    auto *reply = http_.get(request);
    const auto writeAvailable = [reply, file] {
        const QByteArray data = reply->readAll();
        return data.isEmpty() || file->write(data) == data.size();
    };
    connect(reply, &QNetworkReply::readyRead, this, [reply, writeAvailable] {
        if (!writeAvailable())
            reply->abort();
    });
    connect(reply, &QNetworkReply::downloadProgress, this, [this, key](qint64 received, qint64 total) {
        updateModelDownload(key, received, total);
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, file, writeAvailable, destination, name, key] {
        QString error;
        if (!writeAvailable() || file->error() != QFileDevice::NoError)
            error = file->errorString();
        else if (reply->error() != QNetworkReply::NoError)
            error = reply->errorString();
        else if (file->size() < 1000000)
            error = QStringLiteral("The downloaded file is incomplete.");
        if (!error.isEmpty())
            file->cancelWriting();
        else if (!file->commit())
            error = file->errorString();
        reply->deleteLater();
        file->deleteLater();
        if (!error.isEmpty()) {
            finishModelDownload(key, false);
            setStatus(QStringLiteral("Whisper download failed for %1: %2").arg(name, error));
            return;
        }
        db_->setPreference(QStringLiteral("whisper.modelPath"), destination);
        loadWhisperModel();
        finishModelDownload(key, true);
    });
}

void Backend::chooseLocalFiles(const FilePickerOptions &options, std::function<void(const QList<QUrl> &)> apply)
{
    if (filePickerOpen_)
        return;
    filePickerOpen_ = true;
    pickLocalFiles(this, options, [this, apply = std::move(apply)](const QList<QUrl> &files, const QString &error) {
        filePickerOpen_ = false;
        if (!error.isEmpty())
            setStatus(error);
        else if (!files.isEmpty())
            apply(files);
    });
}

void Backend::chooseQuestionBankFiles()
{
    chooseLocalFiles({QStringLiteral("Add question bank files"),
                      QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
                      QStringLiteral("Question banks"), {QStringLiteral("*.json")}, true},
                     [this](const QList<QUrl> &files) { addQuestionBankFiles(files); });
}

void Backend::chooseResumeFile()
{
    chooseLocalFiles({QStringLiteral("Upload resume"),
                      QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
                      QStringLiteral("Resumes"), {QStringLiteral("*.pdf"), QStringLiteral("*.docx"),
                                                  QStringLiteral("*.txt"), QStringLiteral("*.md"),
                                                  QStringLiteral("*.markdown")}},
                     [this, profile = profileId_](const QList<QUrl> &files) {
                         if (profile == profileId_)
                             importResume(files.first().toLocalFile());
                         else
                             setStatus(QStringLiteral("The candidate changed. Choose the resume again."));
                     });
}

void Backend::chooseWhisperFile()
{
    chooseLocalFiles({QStringLiteral("Choose a Whisper model"),
                      QStandardPaths::writableLocation(QStandardPaths::DownloadLocation),
                      QStringLiteral("Whisper models"), {QStringLiteral("*.bin")}},
                     [this](const QList<QUrl> &files) {
                         importWhisperModel(files.first().toLocalFile());
                         loadWhisperModel();
                     });
}

void Backend::importWhisperModel(const QString &path)
{
    const QString local = QUrl(path).isLocalFile() ? QUrl(path).toLocalFile() : path;
    if (!QFile::exists(local)) {
        setStatus(QStringLiteral("That model file was not found."));
        return;
    }
    db_->setPreference(QStringLiteral("whisper.modelPath"), local);
    whisperStatus_ = QStringLiteral("Using %1.").arg(QFileInfo(local).fileName());
    setStatus(whisperStatus_);
    emit settingsChanged();
}

QString Backend::whisperModel() const
{
    const QFileInfo model(preference("whisper.modelPath"));
    return model.isFile() ? model.fileName() : QString();
}

bool Backend::accelerationEnabled() const
{
    return preference(QStringLiteral("whisper.compute"), QStringLiteral("auto")) != QStringLiteral("cpu");
}

void Backend::setAccelerationEnabled(bool enabled)
{
    setPreference(QStringLiteral("whisper.compute"), enabled ? QStringLiteral("auto") : QStringLiteral("cpu"));
}

QString Backend::accelerationStatus() const
{
    if (whisperLoading())
        return whisperStatus_;
    if (!accelerationAvailable())
        return QStringLiteral("CPU only. The optional GPU component is not installed.");
    if (!whisper_.loaded())
        return accelerationEnabled() ? QStringLiteral("Automatic · Checks for a compatible GPU when the model loads.")
                                     : QStringLiteral("CPU only");
    const QString current = QStringLiteral("Active engine · %1").arg(whisper_.computeDescription());
    if (whisper_.prefersGpu() != accelerationEnabled())
        return current + QStringLiteral(" · Change applies on the next model load.");
    return current;
}

bool Backend::prepareWhisperModel()
{
    const auto path = preference("whisper.modelPath");
    const bool gpu = accelerationEnabled();
    if (modelLoading_) return true;
    if (path.isEmpty() && !whisper_.loaded()) {
        whisperStatus_ = "Choose a Whisper model for local transcription.";
        return false;
    }
    if (whisper_.loaded() && whisper_.loadedPath() == path && whisper_.prefersGpu() == gpu) {
        if (whisperStatus_.startsWith("Loading ") || whisperStatus_.startsWith("Using "))
            whisperStatus_ = QFileInfo(path).fileName() + " loaded";
        return true;
    }
    whisperStatus_ = QStringLiteral("Loading %1…").arg(QFileInfo(path).fileName());
    if (whisperBusy_) {
        modelQueued_ = true;
        return true;
    }
    // Only this worker can touch the engines until completion. The GUI
    // continues accepting PCM into LiveWhisper, including complete utterances.
    modelLoading_ = true;
    auto *watcher = new QFutureWatcher<ModelResult>(this);
    connect(watcher, &QFutureWatcher<ModelResult>::finished, this, [this, watcher, path, gpu] {
        const auto result = watcher->result();
        watcher->deleteLater();
        modelLoading_ = false;
        useBasePreview_ = result.preview;
        verifyNumbers_ = result.numbers;
        whisperStatus_ = result.status;
        if (path != preference("whisper.modelPath") || gpu != accelerationEnabled()) {
            prepareWhisperModel();
        } else if (!result.loaded) {
            liveWhisper_.reset();
            speechEndpointTimer_.stop();
            if (history_->active() && transcriptionProvider() == "whisper") {
                sessionState_ = "error";
                history_->transcriptionFailed();
                emit sessionChanged();
            }
            if (development_.playing()) development_.stop();
            setStatus(whisperStatus_);
        } else if (status_.startsWith("Loading ") || (sessionOpen() && !paused_ && !waitingForZoom_
                   && sessionState_ != "error" && transcriptionProvider() == "whisper")) {
            setStatus(whisperStatus_);
        }
        emit settingsChanged();
        transcribeWindow();
    });
    modelFuture_ = QtConcurrent::run([this, path, gpu] {
        ModelResult r;
        r.loaded = whisper_.load(path, &r.status, gpu);
        const QFileInfo selected(path);
        if (r.loaded) r.status = selected.fileName() + " loaded";
        const QString base = WhisperEngine::modelDirectory() + "/ggml-base.en.bin";
        if (r.loaded && !whisper_.accelerated() && selected.size() > WhisperEngine::knownBaseEnglishBytes()
            && QFileInfo(base).size() == WhisperEngine::knownBaseEnglishBytes()) {
            r.preview = previewWhisper_.load(base, nullptr, false);
            if (r.preview) r.status += QStringLiteral(" · base.en live previews");
        } else {
            previewWhisper_.unload();
        }
        const auto alternate = selected.dir().filePath("ggml-large-v3-turbo.bin");
        if (r.loaded && whisper_.computeDescription().startsWith("CUDA (")
            && selected.fileName() != "ggml-large-v3-turbo.bin" && QFileInfo::exists(alternate)) {
            r.numbers = numberVerifier_.load(alternate, nullptr, true)
                && numberVerifier_.computeDescription().startsWith("CUDA (");
            r.status += r.numbers ? QStringLiteral(" · turbo number check") : QStringLiteral(" · number check unavailable");
        }
        return r;
    });
    watcher->setFuture(modelFuture_);
    return true;
}

void Backend::loadWhisperModel()
{
    prepareWhisperModel();
    setStatus(whisperStatus_);
    emit settingsChanged();
}

QUrl Backend::downloadsDirectory() const
{
    return QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
}

void Backend::startPracticeListening()
{
    if (development_.playing() || development_.listening()) {
        setStatus(QStringLiteral("Stop the development test first."));
        return;
    }
    practiceListening_ = true;
    audioTestOnly_ = false;
    syncMeter();
    audioFrameCount_ = 0;
    clearQuestionState();
    sessionState_ = QStringLiteral("listening");
    overlayOpen_ = false;
    const bool modelLoaded = prepareWhisperModel();
    audio_->start(audioDevice_);
    if (!modelLoaded || whisperLoading()) {
        setStatus(whisperStatus_);
    } else {
        setStatus(QStringLiteral("Listening with Whisper · %1").arg(whisper_.computeDescription()));
    }
    emit sessionChanged();
    emit settingsChanged();
}

void Backend::stopPracticeListening()
{
    practiceListening_ = false;
    resetSpeech();
    if (sessionId_ == 0)
        audio_->stop();
    sessionState_ = QStringLiteral("ready");
    setStatus(QStringLiteral("Practice listening stopped."));
    emit sessionChanged();
}

void Backend::startAudioTest()
{
    if (development_.playing() || development_.listening()) {
        setStatus(QStringLiteral("Stop the development test first."));
        return;
    }
    audioTestOnly_ = true;
    syncMeter();
    audioFrameCount_ = 0;
    audio_->start(audioDevice_);
    setStatus(QStringLiteral("Audio test started. This does not require a language model."));
    emit sessionChanged();
}

void Backend::stopAudioTest()
{
    audioTestOnly_ = false;
    if (sessionId_ == 0)
        audio_->stop();
    setStatus(QStringLiteral("Audio test stopped."));
    emit sessionChanged();
}

QString Backend::exampleRecordingPath() const
{
    for (const auto &item : ResourceDownloads::catalog()) {
        if (!item.questions && downloads_.cached(item))
            return downloads_.path(item);
    }
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 6; ++i) {
        const QString candidate = dir.filePath(QStringLiteral("Example Questions.wav"));
        if (QFile::exists(candidate))
            return candidate;
        if (!dir.cdUp())
            break;
    }
    return {};
}

void Backend::replayWavFile(const QString &path)
{
    if (!development_.playing() && !development_.listening())
        beginWavReplay(path);
}

bool Backend::usingWavInput() const
{
    // Local replay reads the original file once. A live API session continues
    // to receive only its selected device, never a direct upload of the WAV.
    return examplePlayback_ == QStringLiteral("playing")
        && (!sessionOpen() || transcriptionProvider() != QStringLiteral("openai"));
}

bool Backend::beginWavReplay(const QString &path)
{
    const QString local = path == QStringLiteral("example") ? exampleRecordingPath()
                         : QUrl(path).isLocalFile() ? QUrl(path).toLocalFile()
                                                    : path;
    QFile file(local);
    if (!file.open(QIODevice::ReadOnly)) {
        setStatus(QStringLiteral("The WAV file could not be opened."));
        return false;
    }
    const QByteArray data = file.readAll();
    if (data.size() < 44 || !data.startsWith("RIFF") || !data.mid(8, 4).startsWith("WAVE")) {
        setStatus(QStringLiteral("That file is not a PCM WAV."));
        return false;
    }
    auto read16 = [](const QByteArray &bytes, int offset) {
        quint16 value = 0;
        if (offset >= 0 && offset + 2 <= bytes.size())
            memcpy(&value, bytes.constData() + offset, 2);
        return value;
    };
    auto read32 = [](const QByteArray &bytes, int offset) {
        quint32 value = 0;
        if (offset >= 0 && offset + 4 <= bytes.size())
            memcpy(&value, bytes.constData() + offset, 4);
        return value;
    };
    replayPcm_.clear();
    int format = 0;
    int channels = 1;
    int rate = 16000;
    int bits = 16;
    int dataOffset = 12;
    while (dataOffset + 8 < data.size()) {
        const QByteArray id = data.mid(dataOffset, 4);
        const quint32 size = read32(data, dataOffset + 4);
        if (size > data.size() - dataOffset - 8)
            break;
        if (id == "fmt " && size >= 16) {
            format = read16(data, dataOffset + 8);
            channels = read16(data, dataOffset + 10);
            rate = int(read32(data, dataOffset + 12));
            bits = read16(data, dataOffset + 22);
        } else if (id == "data") {
            replayPcm_ = data.mid(dataOffset + 8, int(qMin(size, quint32(data.size() - dataOffset - 8))));
            break;
        }
        const int step = 8 + int(size) + int(size % 2);
        if (step <= 0)
            break;
        dataOffset += step;
    }
    if (format != 1 || bits != 16 || replayPcm_.isEmpty() || channels < 1 || channels > 8
        || rate < 8000 || rate > 192000 || replayPcm_.size() % (channels * 2)) {
        setStatus(QStringLiteral("The replay test needs 16-bit PCM audio."));
        return false;
    }
    replayRate_ = rate;
    replayChannels_ = qMax(1, channels);
    replayOffset_ = 0;
    replayQuestionList_ = !development_.playing()
        && (path == QStringLiteral("example") || QFileInfo(local) == QFileInfo(exampleRecordingPath()));
    audioFrameCount_ = 0;
    resetSpeech();
    const bool remote = sessionOpen() && transcriptionProvider() == QStringLiteral("openai");
    const bool modelLoaded = !remote && prepareWhisperModel();
    if (development_.playing()) {
        if (!modelLoaded) {
            setStatus(whisperStatus_);
            return false;
        }
        // Exercise the same silence endpoint as a live speaker.
        replayPcm_.append(QByteArray(rate * channels * 2 * 2, '\0'));
    }
    if (sessionId_ == 0)
        sessionState_ = QStringLiteral("replaying");
    if (!replayTimer_) {
        replayTimer_ = new QTimer(this);
        replayTimer_->setTimerType(Qt::PreciseTimer);
        connect(replayTimer_, &QTimer::timeout, this, [this] {
            const int bytesPerFrame = 2 * replayChannels_;
            const int frames = qMax(1, replayRate_ / 10);
            const int bytes = frames * bytesPerFrame;
            if (replayOffset_ >= replayPcm_.size()) {
                replayTimer_->stop();
                audio_->stopPlayback();
                if (usingWavInput())
                    finishWhisperWindow();
                examplePlayback_ = QStringLiteral("stopped");
                if (sessionId_ == 0)
                    sessionState_ = QStringLiteral("ready");
                if (development_.playing())
                    development_.playbackEnded();
                else
                    setStatus(QStringLiteral("Example recording finished."));
                emit sessionChanged();
                return;
            }
            const QByteArray chunk = replayPcm_.mid(replayOffset_, bytes);
            replayOffset_ += chunk.size();
            audio_->writePlayback(chunk);
            if (!usingWavInput())
                return;
            const QByteArray mono = AudioConvert::toPcm16Mono(chunk, AudioFormat{replayRate_, replayChannels_}, 16000);
            updateAudioLevel(AudioConvert::rmsLevel(mono));
            if (!paused_) {
                audioSamplesSeen_ += mono.size() / 2;
                recentAudio_.appendExample(mono, audioSamplesSeen_);
                if (whisperLoading() || whisper_.loaded())
                    appendWhisperPcm(mono, false);
            }
            ++audioFrameCount_;
            speechDetected_ = !AudioConvert::isSilence(mono);
            emit sessionChanged();
        });
    }
    const bool playing = audio_->startPlayback(QByteArray(), replayRate_, replayChannels_);
    if (!playing)
        setStatus(QStringLiteral("The recording could not be played through the speakers or headphones."));
    else if (remote)
        setStatus(QStringLiteral("Playing the example. Transcription uses the selected audio source."));
    else if (!modelLoaded)
        setStatus(QStringLiteral("Playing the example recording through the default speakers or headphones. Load a Whisper model to transcribe it."));
    else if (whisperLoading())
        setStatus(whisperStatus_);
    else if (development_.playing())
        setStatus(QStringLiteral("Transcribing the test recording · %1").arg(whisper_.computeDescription()));
    else
        setStatus(QStringLiteral("Transcribing the example recording · %1").arg(whisper_.computeDescription()));
    examplePlayback_ = QStringLiteral("playing");
    replayTimer_->start(100);
    emit sessionChanged();
    emit settingsChanged();
    return true;
}

void Backend::toggleExampleWav()
{
    if (history_->active()) {
        setStatus("Finish the interview before playing an example.");
        return;
    }
    if (development_.playing() || development_.listening()) {
        setStatus(QStringLiteral("Stop the development test first."));
        return;
    }
    if (examplePlayback_ == QStringLiteral("playing")) {
        if (replayTimer_)
            replayTimer_->stop();
        audio_->setPlaybackPaused(true);
        if (usingWavInput())
            finishWhisperWindow();
        examplePlayback_ = QStringLiteral("paused");
        setStatus(QStringLiteral("Example recording paused."));
        emit sessionChanged();
        return;
    }
    if (examplePlayback_ == QStringLiteral("paused") && replayOffset_ < replayPcm_.size()) {
        // Finish any live utterance. Recovery keeps separate audio for each source.
        if ((sessionOpen() || practiceListening_) && transcriptionProvider() != QStringLiteral("openai"))
            finishWhisperWindow();
        audio_->setPlaybackPaused(false);
        examplePlayback_ = QStringLiteral("playing");
        if (replayTimer_)
            replayTimer_->start(100);
        setStatus(QStringLiteral("Playing the example recording through the default speakers or headphones."));
        emit sessionChanged();
        return;
    }
    replayWavFile(QStringLiteral("example"));
}

void Backend::noteAudio(const QByteArray &pcm24k)
{
    ++audioFrameCount_;
    speechDetected_ = !AudioConvert::isSilence(pcm24k);
    if (audioTestOnly_)
        return;
    const QByteArray mono = AudioConvert::toPcm16Mono(pcm24k, AudioFormat{24000, 1}, kWhisperSampleRate);
    const bool couldRecover = canRecoverQuestion();
    recentAudio_.appendDevice(mono, speechDetected_);
    audioSamplesSeen_ += mono.size() / 2;
    if (history_->active())
        history_->zoomAudio(mono, audioSamplesSeen_);
    if (!couldRecover && canRecoverQuestion())
        emit sessionChanged();
    if (transcriptionProvider() != QStringLiteral("whisper"))
        return;
    if (!whisperLoading() && !whisper_.loaded())
        return;
    appendWhisperPcm(mono, true);
}

void Backend::resetSpeech()
{
    speechEndpointTimer_.stop();
    pauseProbeTimer_.stop();
    lastVoice_.invalidate();
    predictionAttempted_ = false;
    previewStart_ = -1;
    previewFigures_.clear();
    cancelPreview_ = true;
    ++whisperSerial_;
    ++matchSerial_;
    cancelQuestionCheck();
    latestSpeechStart_ = -1;
    conversation_.finishLiveSpeech();
    collecting_ = false;
    liveWhisper_.reset();
    accumulatedTranscript_.clear();
    pendingFigures_.clear();
    inSpeech_ = false;
    remoteSilenceBytes_ = 0;
    speechBuffer_.clear();
    turn_.reset();
    transcripts_.reset();
    resetRecovery();
    publishHeard({});
}

bool Backend::canRecoverQuestion() const
{
    return !paused_ && !recoveringQuestion_ && recentAudio_.available();
}

void Backend::resetRecovery()
{
    ++recoverySerial_;
    recentAudio_.clear();
    pendingRecoveryAudio_.clear();
    recoveringQuestion_ = false;
    recoveryStatus_.clear();
    recoveryContext_.reset();
    recoveredQuestions_.clear();
    answeredQuestions_.clear();
    recoveredQuestionIndex_ = -1;
    recoveredThrough_ = -1;
}

void Backend::recoverRecentQuestion()
{
    if (!canRecoverQuestion())
        return;
    if (!whisperLoading() && !whisper_.loaded() && preference(QStringLiteral("whisper.modelPath")).isEmpty()) {
        recoveryStatus_ = QStringLiteral("Choose a local Whisper model in Settings → Transcription.");
        emit sessionChanged();
        return;
    }
    const auto snapshot = recentAudio_.snapshot(audioSamplesSeen_);
    if (!predictedSpeech_.isEmpty())
        cancelQuestionCheck();
    recoverySnapshotEnd_ = snapshot.endSample;
    recoveryTurnRevision_ = liveTurnRevision_;
    recoveryContext_ = conversation_;
    pendingRecoveryAudio_ = snapshot.audio;
    recoveringQuestion_ = true;
    recoveryStatus_ = QStringLiteral("Checking the last 15 seconds…");
    recoveredQuestions_.clear();
    recoveredQuestionIndex_ = -1;
    emit sessionChanged();
    transcribeWindow();
}

void Backend::transcribeRecovery()
{
    whisperBusy_ = true;
    const QByteArray snapshot = std::exchange(pendingRecoveryAudio_, {});
    const QString prompt = vocabulary_.prompt();
    const bool useLiveWhisper = whisper_.loaded();
    const QString modelPath = useLiveWhisper ? QString() : preference(QStringLiteral("whisper.modelPath"));
    const bool preferGpu = accelerationEnabled();
    const int serial = recoverySerial_;
    auto *watcher = new QFutureWatcher<RecoveryDecode>(this);
    connect(watcher, &QFutureWatcher<RecoveryDecode>::finished, this, [this, watcher, serial] {
        whisperBusy_ = false;
        const auto [segments, error] = watcher->result();
        watcher->deleteLater();
        if (serial == recoverySerial_) {
            recoveringQuestion_ = false;
            QStringList answered = answeredQuestions_;
            if (!liveAnswer_.isEmpty())
                answered.append(liveQuestion_);
            QStringList normalized;
            for (const auto &segment : segments)
                normalized.append(TranscriptReconciler::normalizeHeard(segment));
            recoveredQuestions_ = QuestionRecognizer::recoveryQuestions(vocabulary_.correctSegments(normalized), answered);
            if (!error.isEmpty())
                recoveryStatus_ = error;
            else if (recoveredQuestions_.isEmpty())
                recoveryStatus_ = QStringLiteral("No unanswered question found in the last 15 seconds.");
            else if (liveTurnRevision_ != recoveryTurnRevision_ && liveQuestionEndSample_ > recoverySnapshotEnd_)
                recoveryStatus_ = QStringLiteral("Choose a recovered question.");
            else
                chooseRecoveredQuestion(0);
            emit sessionChanged();
        }
        transcribeWindow();
    });
    recoveryFuture_ = QtConcurrent::run([this, snapshot, prompt, useLiveWhisper, modelPath, preferGpu] {
        RecoveryDecode result;
        const auto *pcm = reinterpret_cast<const qint16 *>(snapshot.constData());
        if (std::none_of(pcm, pcm + snapshot.size() / 2, [](qint16 sample) { return sample > 32 || sample < -32; }))
            return result;
        QVector<float> samples(snapshot.size() / 2);
        for (qsizetype i = 0; i < samples.size(); ++i)
            samples[i] = pcm[i] / 32768.f;
        if (useLiveWhisper) {
            whisper_.transcribe(samples, prompt, &result.second, &result.first);
        } else {
            WhisperEngine recoveryWhisper;
            if (recoveryWhisper.load(modelPath, &result.second, preferGpu))
                recoveryWhisper.transcribe(samples, prompt, &result.second, &result.first);
        }
        return result;
    });
    watcher->setFuture(recoveryFuture_);
}

void Backend::chooseRecoveredQuestion(int index)
{
    if (paused_ || recoveringQuestion_ || index < 0 || index >= recoveredQuestions_.size()
        || (index == recoveredQuestionIndex_ && liveQuestion_ == recoveredQuestions_.at(index)))
        return;
    ++matchSerial_;
    cancelQuestionCheck();
    conversation_.finishLiveSpeech();
    recoveredThrough_ = recoverySnapshotEnd_;
    recoveredQuestionIndex_ = index;
    recoveryStatus_.clear();
    applyUtterance(recoveredQuestions_.at(index), true, {}, true, true);
}

void Backend::finishWhisperWindow()
{
    speechEndpointTimer_.stop();
    pauseProbeTimer_.stop();
    lastVoice_.invalidate();
    liveWhisper_.finish();
    transcribeWindow();
}

void Backend::appendWhisperPcm(const QByteArray &mono16, bool live)
{
    const bool wasActive = liveWhisper_.active();
    const bool example = !live && replayQuestionList_;
    const bool voiced = liveWhisper_.append(mono16, audioSamplesSeen_, example);
    if (!example && !wasActive && liveWhisper_.active())
        speechResumed();
    if (voiced && !predictedSpeech_.isEmpty())
        cancelQuestionCheck();
    if (!wasActive && voiced)
        predictionAttempted_ = false;
    if (!liveWhisper_.active()) {
        speechEndpointTimer_.stop();
        pauseProbeTimer_.stop();
        lastVoice_.invalidate();
    } else if (live && voiced) {
        lastVoice_.start();
        pauseProbeTimer_.start(LiveWhisper::pauseProbeMs);
        speechEndpointTimer_.start(LiveWhisper::endpointMs + 100);
    }
    transcribeWindow();
}

int Backend::pauseDuration() const
{
    return qMax(liveWhisper_.quietMs(), lastVoice_.isValid() ? int(lastVoice_.elapsed()) : 0);
}

void Backend::considerPause(qint64 voiceEnd, qint64 firstSample, qint64 endSample,
                            const WindowResult &result, const QString &joined, bool example)
{
    if (!liveWhisper_.stillPaused(voiceEnd) || endSample <= recoveredThrough_ || recoveringQuestion_
        || (recoveredThrough_ >= 0 && endSample - recoveredThrough_ <= kRecoveryEchoSamples)
        || !result.conflict.isEmpty() || !pendingFigures_.isEmpty() || checkingQuestion_
        || !conversation_.pendingLiveSpeech().isEmpty() || (!turn_.awaitingChoice() && !turn_.preview({}).isEmpty()))
        return;
    const auto request = turn_.preview(joined);
    const bool saved = savedAnswerFor(request).questionId != 0;
    const auto policy = QuestionRecognizer::pausePolicy(request, saved);
    if (!policy.waitMs)
        return;
    const int delay = qMax(0, policy.waitMs - pauseDuration());
    const auto commit = [this, serial = whisperSerial_, voiceEnd, firstSample, endSample, result, joined, example] {
        if (serial != whisperSerial_ || paused_ || recoveringQuestion_ || endSample <= recoveredThrough_
            || !liveWhisper_.commitPause(voiceEnd))
            return;
        pauseProbeTimer_.stop();
        speechEndpointTimer_.stop();
        lastVoice_.invalidate();
        if (history_->active())
            history_->zoomFinal(sessionId_, firstSample, endSample, result.text.trimmed(), true);
        accumulatedTranscript_.clear();
        handleUtterance(joined, true, endSample, example);
        emit sessionChanged();
    };
    if (!delay) {
        commit();
        return;
    }
    if (policy.predict && !turn_.awaitingChoice() && delay >= 80 && !predictionAttempted_ && !example && usesChatGptQuestionCheck()) {
        predictionAttempted_ = true;
        checkLiveQuestion(joined, endSample, true);
    }
    QTimer::singleShot(delay, Qt::PreciseTimer, this, commit);
}

void Backend::transcribeWindow()
{
    if (whisperBusy_) {
        // Prefer a full pause decode to an outdated preview. A slow full
        // decode can also satisfy the normal endpoint for identical speech.
        const bool outdated = decodingProbe_ >= 0
            ? !liveWhisper_.stillPaused(decodingProbe_) && !liveWhisper_.queuedProbe(decodingProbe_)
            : liveWhisper_.hasFinal() || pauseDuration() >= LiveWhisper::pauseProbeMs;
        if (outdated || !pendingRecoveryAudio_.isEmpty())
            cancelPreview_ = true;
        return;
    }
    if (modelQueued_) {
        modelQueued_ = false;
        prepareWhisperModel();
    }
    if (modelLoading_) return;
    if (!pendingRecoveryAudio_.isEmpty()) {
        transcribeRecovery();
        return;
    }
    if (!whisper_.loaded() || paused_)
        return;
    auto next = liveWhisper_.take(pauseDuration());
    if (!next)
        return;
    auto &window = *next;
    const bool frozen = window.final;
    decodingProbe_ = frozen ? -1 : window.probeVoiceEnd;
    const bool probe = decodingProbe_ >= 0;
    cancelPreview_ = false;
    whisperBusy_ = true;
    transcribing_ = true;
    emit sessionChanged();
    const int serial = whisperSerial_;
    auto *watcher = new QFutureWatcher<WindowResult>(this);
    connect(watcher, &QFutureWatcher<WindowResult>::finished, this,
            [this, watcher, serial, frozen = window.final, endpoint = window.endpoint, example = window.example,
             pause = window.pause, endSample = window.endSample, voiceEnd = decodingProbe_,
             session = sessionId_, firstSample = window.firstSample]() mutable {
        whisperBusy_ = false;
        decodingProbe_ = -1;
        transcribing_ = false;
        auto result = watcher->result();
        const QString text = result.text.trimmed();
        watcher->deleteLater();
        if (voiceEnd >= 0 && serial == whisperSerial_ && !paused_ && !cancelPreview_
            && liveWhisper_.queuedProbe(voiceEnd) && !result.failed && !text.isEmpty()
            && !TranscriptReconciler::loopingPreview(text)) {
            endSample = liveWhisper_.take()->endSample;
            frozen = endpoint = true;
        }
        if (frozen && serial == whisperSerial_ && history_->active() && !result.failed)
            history_->zoomFinal(session, firstSample, endSample, text, endpoint);
        if (serial == whisperSerial_ && !paused_ && (frozen || !cancelPreview_)) {
            if (!frozen && voiceEnd < 0)
                liveWhisper_.previewFinished(result.elapsedMs);
            if (text.isEmpty() || text.startsWith(QStringLiteral("Whisper")) || text.startsWith(QStringLiteral("Not enough speech"))
                || text.startsWith(QStringLiteral("Load a Whisper model"))) {
                if (!text.isEmpty())
                    whisperStatus_ = text;
            } else if ((frozen || ((voiceEnd < 0 || liveWhisper_.stillPaused(voiceEnd)) && liveWhisper_.acceptPreview(text)))
                       && ((!endpoint && !pause) || endSample > recoveredThrough_)) {
                // Match overlap against what the decoder actually said, then resolve names
                // across the boundary, including "Project" and its name in separate windows.
                const QString stitched = TranscriptReconciler::stitch(accumulatedTranscript_, TranscriptReconciler::normalizeHeard(text));
                const QString joined = vocabulary_.correctNames(stitched);
                publishHeard(turn_.preview(joined));
                const bool commit = endpoint || (pause && (QuestionRecognizer::completeAtPause(joined)
                                                           || savedAnswerFor(joined).questionId));
                // A live endpoint can include the same speech plus silence after the recovery click.
                const bool canBeEcho = commit && recoveredThrough_ >= 0 && endSample - recoveredThrough_ <= kRecoveryEchoSamples;
                const bool sameQuestion = canBeEcho && !QuestionRecognizer::recoveryQuestions({joined}).isEmpty()
                    && QuestionRecognizer::recoveryQuestions({joined}, recoveredQuestions_).isEmpty();
                if (!sameQuestion) {
                    // Playback can outrun generation. Keep the old request as
                    // context, without merging it or its uncertainty into a
                    // new, complete question. Previews never supersede it.
                    if (example && checkingQuestion_ && commit && QuestionRecognizer::completeAtPause(joined)) {
                        cancelQuestionCheck();
                        if (!pendingFigures_.isEmpty())
                            conversation_.appendLiveSpeech(QStringLiteral("[Uncertain audio: %1]").arg(pendingFigures_));
                        pendingFigures_.clear();
                        conversation_.finishLiveSpeech();
                    }
                    // Compare only aligned readings from the same audio. A
                    // provisional conflict must not survive a resumed clause.
                    if ((frozen || voiceEnd >= 0) && result.conflict.isEmpty()
                        && previewStart_ == firstSample && !previewFigures_.isEmpty() && usesChatGptQuestionCheck())
                        result.conflict = TranscriptReconciler::figureConflict(text, previewFigures_);
                    if (!frozen) {
                        previewStart_ = firstSample;
                        static const QRegularExpression digits(QStringLiteral(R"(\d)"));
                        previewFigures_ = digits.match(text).hasMatch() ? text : QString();
                    }
                    if (frozen && !result.conflict.isEmpty() && !pendingFigures_.contains(result.conflict)) {
                        if (!pendingFigures_.isEmpty())
                            pendingFigures_ += QStringLiteral(", ");
                        pendingFigures_ += result.conflict;
                        pendingFigures_.truncate(160);
                    }
                    handleUtterance(joined, commit, endSample, example);
                    if (!frozen && voiceEnd >= 0)
                        considerPause(voiceEnd, firstSample, endSample, result, joined, example);
                } else {
                    turn_.reset();
                }
                if (frozen)
                    accumulatedTranscript_ = commit ? QString() : stitched;
            }
            if (endpoint)
                accumulatedTranscript_.clear();
        }
        emit sessionChanged();
        transcribeWindow();
    });
    const QString prompt = vocabulary_.prompt();
    const bool verify = (frozen || probe) && verifyNumbers_ && usesChatGptQuestionCheck();
    auto *engine = !frozen && !probe && useBasePreview_ ? &previewWhisper_ : &whisper_;
    whisperFuture_ = QtConcurrent::run([this, samples = std::move(window.samples), prompt, verify, frozen, probe, engine]() mutable {
        QElapsedTimer elapsed;
        elapsed.start();
        // A suspended device or the end of a WAV may leave a very short reply.
        if (samples.size() < kWhisperSampleRate)
            samples.resize(kWhisperSampleRate);
        QString error;
        const auto pass = frozen ? WhisperEngine::Pass::Full : probe ? WhisperEngine::Pass::Pause : WhisperEngine::Pass::Preview;
        const QString text = engine->transcribe(samples, prompt, &error, nullptr, frozen ? nullptr : &cancelPreview_, pass);
        WindowResult result{error.isEmpty() ? text : error, {}, !error.isEmpty(), elapsed.elapsed()};
        static const QRegularExpression digits(QStringLiteral(R"(\d)"));
        if (verify && error.isEmpty() && text.contains(digits)) {
            const auto second = numberVerifier_.transcribe(samples, prompt, &error);
            if (error.isEmpty())
                result.conflict = TranscriptReconciler::figureConflict(text, second);
        }
        return result;
    });
    watcher->setFuture(whisperFuture_);
}

}  // namespace ic
