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
constexpr int kRecoveryMinBytes = kWhisperSampleRate;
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
                           ? QStringLiteral("Choose a live answer provider in Settings → Model routing.")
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
        auto *reply = ollama_.chat(model, instructions + QStringLiteral("\nReturn one JSON object and no other text."), input, true,
                     onChunk, [done, model](bool ok, const QString &text, const QString &error) {
                         CompletionResult result;
                         result.ok = ok && extractJsonObject(text).isEmpty() == false;
                         result.text = text;
                         result.model = model;
                         if (result.ok)
                             result.text = QString::fromUtf8(QJsonDocument(extractJsonObject(text)).toJson(QJsonDocument::Compact));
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
    const QString dir = appDataDirectory() + QStringLiteral("/examples");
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
    emit settingsChanged();
    setStatus(QStringLiteral("AI configuration updated. Nothing was sent yet."));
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

void Backend::refreshChatGptModels()
{
    chatgpt_.listModels([this](const QList<QPair<QString, QString>> &models, const QString &error) {
        if (!error.isEmpty()) {
            chatgptStatus_ = error;
        } else {
            chatgptModels_.clear();
            const QString selected = preference(QStringLiteral("chatgpt.model"));
            bool selectionAvailable = false;
            for (const auto &model : models) {
                chatgptModels_.push_back(QVariantMap{{QStringLiteral("slug"), model.first},
                                                     {QStringLiteral("name"), model.second}});
                selectionAvailable |= model.first == selected;
            }
            if (!models.isEmpty() && !selectionAvailable)
                db_->setPreference(QStringLiteral("chatgpt.model"), models.first().first);
            chatgptStatus_ = QStringLiteral("ChatGPT models loaded. You can now test inference.");
        }
        setStatus(chatgptStatus_);
        emit settingsChanged();
    });
}

void Backend::detectOllama()
{
    ollama_.setBaseUrl(preference(QStringLiteral("ollama.baseUrl"), QStringLiteral("http://127.0.0.1:11434")));
    ollama_.probe([this](OllamaProbe probe) {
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
        setStatus(ollamaStatus_);
        emit settingsChanged();
        refreshOllamaModels();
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
    if (chat.isEmpty())
        ollamaStatus_ = QStringLiteral("Ollama is running, but none of the installed models can write answers.");
    else
        ollamaStatus_ = QStringLiteral("Ollama is running. Answers use %1%2.")
                            .arg(chat, embed.isEmpty() ? QString() : QStringLiteral(". Embeddings use %1").arg(embed));
}

void Backend::refreshOllamaModels(bool announce)
{
    ollama_.listModels([this, announce](const QVector<OllamaModel> &models, const QString &error) {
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
        const char *url;
    };
    const Offer catalog[] = {
        {"qwen2.5:3b", "3.1B", "1.9 GB", "chat", "https://ollama.com/library/qwen2.5:3b"},
        {"qwen2.5:7b", "7B", "4.7 GB", "chat", "https://ollama.com/library/qwen2.5:7b"},
        {"qwen2.5:14b", "14B", "9.0 GB", "chat", "https://ollama.com/library/qwen2.5:14b"},
        {"qwen3.5:9b", "9.0B", "6.6 GB", "chat", "https://ollama.com/library/qwen3.5:9b"},
        {"nomic-embed-text", "137M", "274 MB", "embed", "https://ollama.com/library/nomic-embed-text"},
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
        const bool active = selected == offerName || selected.startsWith(offerName + QLatin1Char(':'));
        out.push_back(QVariantMap{
            {QStringLiteral("name"), offerName},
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
}

QVariantList Backend::whisperOffers() const
{
    struct Offer {
        const char *name;
        const char *parameters;
        qint64 bytes;
    };
    const Offer catalog[] = {
        {"tiny.en", "39M", 77704715},
        {"base.en", "74M", WhisperEngine::knownBaseEnglishBytes()},
        {"small.en", "244M", 487614201},
        {"medium.en", "769M", 1533774781},
        {"large-v3-turbo", "809M", 1624555275},
    };
    const QString selected = preference(QStringLiteral("whisper.modelPath"));
    QVariantList out;
    for (const auto &offer : catalog) {
        const QString file = QStringLiteral("ggml-%1.bin").arg(QLatin1String(offer.name));
        const QString stored = WhisperEngine::modelDirectory() + QLatin1Char('/') + file;
        const QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) + QLatin1Char('/') + file;
        const bool installed = QFile::exists(stored) || QFile::exists(downloads) || selected.endsWith(file);
        const QString size = offer.bytes >= 1000000000
                                 ? QStringLiteral("%1 GB").arg(offer.bytes / 1000000000.0, 0, 'f', 2)
                                 : QStringLiteral("%1 MB").arg(offer.bytes / 1000000.0, 0, 'f', 1);
        out.push_back(QVariantMap{
            {QStringLiteral("name"), QString::fromLatin1(offer.name)},
            {QStringLiteral("parameters"), QString::fromLatin1(offer.parameters)},
            {QStringLiteral("bytes"), offer.bytes},
            {QStringLiteral("size"), size},
            {QStringLiteral("url"), QStringLiteral("https://huggingface.co/ggerganov/whisper.cpp/blob/main/%1").arg(file)},
            {QStringLiteral("installed"), installed},
            {QStringLiteral("selected"), selected.endsWith(file)},
            {QStringLiteral("active"), selected.endsWith(file)},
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

bool Backend::prepareWhisperModel()
{
    QString error;
    const QString path = preference(QStringLiteral("whisper.modelPath"));
    const bool preferCuda = preference(QStringLiteral("whisper.compute"), QStringLiteral("auto")) != QStringLiteral("cpu");
    const bool loaded = whisper_.load(path, &error, preferCuda);
    whisperStatus_ = loaded ? QStringLiteral("%1 loaded · %2").arg(QFileInfo(path).fileName(), whisper_.computeDescription())
                           : error;
    verifyNumbers_ = false;
    const auto alternate = QFileInfo(path).dir().filePath(QStringLiteral("ggml-large-v3-turbo.bin"));
    if (loaded && !whisperBusy_ && whisper_.computeDescription().startsWith(QStringLiteral("CUDA ("))
        && QFileInfo(path).fileName() != QStringLiteral("ggml-large-v3-turbo.bin") && QFileInfo::exists(alternate)) {
        QString alternateError;
        verifyNumbers_ = numberVerifier_.load(alternate, &alternateError, true)
            && numberVerifier_.computeDescription().startsWith(QStringLiteral("CUDA ("));
        whisperStatus_ += verifyNumbers_ ? QStringLiteral(" · turbo number check")
                                         : QStringLiteral(" · number check unavailable");
    }
    return loaded;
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
    if (!canPractice()) {
        setStatus(preparationNotice_.isEmpty()
                      ? QStringLiteral("Load a preparation before listening.")
                      : preparationNotice_);
        return;
    }
    reloadQuestions();
    practiceListening_ = true;
    audioTestOnly_ = false;
    audioFrameCount_ = 0;
    clearQuestionState();
    sessionState_ = QStringLiteral("listening");
    overlayOpen_ = false;
    const bool modelLoaded = prepareWhisperModel();
    audio_->start(audioDevice_);
    if (!modelLoaded) {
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
    audioFrameCount_ = 0;
    resetSpeech();
    reloadQuestions();
    const bool modelLoaded = prepareWhisperModel();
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
                examplePlayback_ = QStringLiteral("stopped");
                if (!utteranceClosed_ && !whisperSamples_.isEmpty())
                    queueWhisperWindow(true);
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
            const QByteArray mono = AudioConvert::toPcm16Mono(chunk, AudioFormat{replayRate_, replayChannels_}, 16000);
            if (!paused_) {
                recentAudio_.append(mono);
                audioSamplesSeen_ += mono.size() / 2;
                appendWhisperPcm(mono);
            }
            ++audioFrameCount_;
            speechDetected_ = !AudioConvert::isSilence(mono);
            if (speechDetected_ && whisperSamples_.size() > 16000 * 2)
                transcribeWindow();
            emit sessionChanged();
        });
    }
    const bool playing = audio_->startPlayback(QByteArray(), replayRate_, replayChannels_);
    if (!playing)
        setStatus(QStringLiteral("The recording could not be played through the speakers or headphones."));
    else if (!modelLoaded)
        setStatus(QStringLiteral("Playing the example recording through the default speakers or headphones. Load a Whisper model to transcribe it."));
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
        resetRecovery();
        examplePlayback_ = QStringLiteral("paused");
        setStatus(QStringLiteral("Example recording paused."));
        emit sessionChanged();
        return;
    }
    if (examplePlayback_ == QStringLiteral("paused") && replayOffset_ < replayPcm_.size()) {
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
    recentAudio_.append(mono);
    audioSamplesSeen_ += mono.size() / 2;
    if (history_->active())
        history_->zoomAudio(mono, audioSamplesSeen_);
    if (!couldRecover && canRecoverQuestion())
        emit sessionChanged();
    if (preference(QStringLiteral("ai.transcription"), QStringLiteral("whisper")) != QStringLiteral("whisper"))
        return;
    if (!whisper_.loaded())
        return;
    appendWhisperPcm(mono);
    if (speechDetected_ && whisperSamples_.size() > 16000)
        transcribeWindow();
}

void Backend::resetSpeech()
{
    zoomEndpointTimer_.stop();
    ++whisperSerial_;
    ++matchSerial_;
    cancelQuestionCheck();
    latestSpeechStart_ = -1;
    conversation_.finishLiveSpeech();
    collecting_ = false;
    queuedWhisper_.clear();
    whisperSamples_.clear();
    accumulatedTranscript_.clear();
    pendingFigures_.clear();
    utteranceClosed_ = true;
    silenceMs_ = 0;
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
    return !paused_ && !recoveringQuestion_ && recentAudio_.size() >= kRecoveryMinBytes;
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
    if (!whisper_.loaded() && preference(QStringLiteral("whisper.modelPath")).isEmpty()) {
        recoveryStatus_ = QStringLiteral("Choose a local Whisper model in Settings → Transcription.");
        emit sessionChanged();
        return;
    }
    recoverySnapshotEnd_ = audioSamplesSeen_;
    recoveryTurnRevision_ = liveTurnRevision_;
    recoveryContext_ = conversation_;
    pendingRecoveryAudio_ = recentAudio_.snapshot();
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
    const QString prompt = whisperPrompt_;
    const bool useLiveWhisper = whisper_.loaded();
    const QString modelPath = useLiveWhisper ? QString() : preference(QStringLiteral("whisper.modelPath"));
    const bool preferCuda = preference(QStringLiteral("whisper.compute"), QStringLiteral("auto")) != QStringLiteral("cpu");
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
            recoveredQuestions_ = QuestionRecognizer::recoveryQuestions(normalized, answered);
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
        if (!pendingRecoveryAudio_.isEmpty() || !queuedWhisper_.isEmpty())
            transcribeWindow();
    });
    recoveryFuture_ = QtConcurrent::run([this, snapshot, prompt, useLiveWhisper, modelPath, preferCuda] {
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
            if (recoveryWhisper.load(modelPath, &result.second, preferCuda))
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

void Backend::queueWhisperWindow(bool endpoint, int omittedSamples)
{
    if (whisperSamples_.isEmpty())
        return;
    // Silence detection can close the window before its last frame is added to whisperSamples_.
    // Preserve the existing live endpoint and describe the actual first sample separately.
    queuedWhisper_.enqueue({whisperSamples_, endpoint, audioSamplesSeen_,
                            audioSamplesSeen_ - omittedSamples - whisperSamples_.size()});
    if (endpoint) {
        zoomEndpointTimer_.stop();
        utteranceClosed_ = true;
        whisperSamples_.clear();
    } else {
        // A little shared audio lets the text join across a window boundary.
        whisperSamples_ = whisperSamples_.last(16000);
    }
    transcribeWindow();
}

void Backend::appendWhisperPcm(const QByteArray &mono16)
{
    const int sampleCount = mono16.size() / 2;
    if (!sampleCount)
        return;
    const bool silent = AudioConvert::isSilence(mono16);
    if (silent && utteranceClosed_)
        return;
    if (silent) {
        silenceMs_ += qMax(1, sampleCount * 1000 / 16000);
        if (silenceMs_ >= endpointSilenceMs) {
            queueWhisperWindow(true, sampleCount);
            return;
        }
    } else {
        if (sessionOpen() && audioDevice_ == QStringLiteral("Zoom only"))
            zoomEndpointTimer_.start(endpointSilenceMs + 100);
        if (utteranceClosed_)
            speechResumed();
        silenceMs_ = 0;
        utteranceClosed_ = false;
    }
    const auto *samples = reinterpret_cast<const qint16 *>(mono16.constData());
    for (int i = 0; i < sampleCount; ++i)
        whisperSamples_.push_back(samples[i] / 32768.f);
    // Preserve clauses that cross the old 12 s cut. Leave room for endpoint
    // silence inside Whisper's 30 s context. Prefer an actual pause to a split.
    if (whisperSamples_.size() >= 16000 * 24 && (!silent || whisperSamples_.size() >= 16000 * 27))
        queueWhisperWindow(false);
}

void Backend::transcribeWindow()
{
    if (whisperBusy_)
        return;
    if (!pendingRecoveryAudio_.isEmpty()) {
        transcribeRecovery();
        return;
    }
    if (!whisper_.loaded())
        return;
    const bool frozen = !queuedWhisper_.isEmpty();
    if (!frozen && whisperSamples_.size() < 8000)
        return;
    const WhisperWindow window = frozen ? queuedWhisper_.dequeue() : WhisperWindow{whisperSamples_, false, audioSamplesSeen_};
    whisperBusy_ = true;
    transcribing_ = true;
    emit sessionChanged();
    const int serial = whisperSerial_;
    auto *watcher = new QFutureWatcher<WindowResult>(this);
    connect(watcher, &QFutureWatcher<WindowResult>::finished, this,
            [this, watcher, serial, frozen, endpoint = window.endpoint, endSample = window.endSample,
             session = sessionId_, firstSample = window.firstSample] {
        whisperBusy_ = false;
        transcribing_ = false;
        const auto result = watcher->result();
        const QString text = result.text.trimmed();
        watcher->deleteLater();
        if (frozen && serial == whisperSerial_ && history_->active() && !result.failed)
            history_->zoomFinal(session, firstSample, endSample, text, endpoint);
        if (serial == whisperSerial_ && !paused_ && (frozen || queuedWhisper_.isEmpty())) {
            if (text.isEmpty() || text.startsWith(QStringLiteral("Whisper")) || text.startsWith(QStringLiteral("Not enough speech"))
                || text.startsWith(QStringLiteral("Load a Whisper model"))) {
                if (!text.isEmpty())
                    whisperStatus_ = text;
            } else if (!endpoint || endSample > recoveredThrough_) {
                const QString joined = TranscriptReconciler::stitch(accumulatedTranscript_, TranscriptReconciler::normalizeHeard(text));
                publishHeard(turn_.preview(joined));
                // A live endpoint can include the same speech plus silence after the recovery click.
                const bool canBeEcho = endpoint && recoveredThrough_ >= 0 && endSample - recoveredThrough_ <= kRecoveryEchoSamples;
                const bool sameQuestion = canBeEcho && !QuestionRecognizer::recoveryQuestions({joined}).isEmpty()
                    && QuestionRecognizer::recoveryQuestions({joined}, recoveredQuestions_).isEmpty();
                if (!sameQuestion) {
                    if (!result.conflict.isEmpty() && !pendingFigures_.contains(result.conflict)) {
                        if (!pendingFigures_.isEmpty())
                            pendingFigures_ += QStringLiteral(", ");
                        pendingFigures_ += result.conflict;
                        pendingFigures_.truncate(160);
                    }
                    handleUtterance(joined, endpoint, endSample);
                } else {
                    turn_.reset();
                }
                if (frozen)
                    accumulatedTranscript_ = joined;
            }
            if (endpoint)
                accumulatedTranscript_.clear();
        }
        emit sessionChanged();
        if (!pendingRecoveryAudio_.isEmpty() || !queuedWhisper_.isEmpty())
            transcribeWindow();
    });
    const QString prompt = whisperPrompt_;
    const bool verify = frozen && verifyNumbers_ && usesChatGptQuestionCheck();
    whisperFuture_ = QtConcurrent::run([this, samples = window.samples, prompt, verify] {
        QString error;
        const QString text = whisper_.transcribe(samples, prompt, &error);
        WindowResult result{error.isEmpty() ? text : error, {}, !error.isEmpty()};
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
