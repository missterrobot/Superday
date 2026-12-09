#include "app/Backend.h"

#include "audio/AudioConvert.h"
#include "example/ExampleInterview.h"
#include "security/CredentialStore.h"

#include <cstring>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QProcess>
#include <QStandardPaths>
#include <QtConcurrent>

namespace ic {
namespace {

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
                           ? QStringLiteral("Refinement is disabled.")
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
                           const std::function<void(const QString &)> &onChunk)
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
        ollama_.chat(model, instructions + QStringLiteral("\nReturn one JSON object and no other text."), input, true,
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
                     }, ollamaSchema);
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
        chatgpt_.infer(model, instructions + QStringLiteral("\nReturn one JSON object and no other text."), input, onChunk,
                       [done, model](bool ok, const QString &text, const QString &error) {
                           CompletionResult result;
                           const auto obj = extractJsonObject(text);
                           result.ok = ok && !obj.isEmpty();
                           result.text = result.ok ? QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)) : text;
                           result.error = result.ok ? QString() : error;
                           result.model = model;
                           done(result);
                       });
        return;
    }
    Q_UNUSED(maxTokens);
    ai_.complete(modelHint, instructions, input, schema, maxTokens, done);
}

void Backend::loadExampleInterview()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/examples");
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
    setPage(QStringLiteral("practice"));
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
    chatgpt_.startSignIn();
    setStatus(QStringLiteral("A browser window should open for ChatGPT sign-in."));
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
                       setStatus(ok ? QStringLiteral("ChatGPT inference returned: %1").arg(text.left(80)) : error);
                   });
}

void Backend::refreshChatGptModels()
{
    chatgpt_.listModels([this](const QList<QPair<QString, QString>> &models, const QString &error) {
        chatgptModels_.clear();
        for (const auto &model : models) {
            chatgptModels_.push_back(QVariantMap{{QStringLiteral("slug"), model.first},
                                                 {QStringLiteral("name"), model.second}});
        }
        if (!error.isEmpty())
            setStatus(error);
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
        ollamaModels_.push_back(QVariantMap{
            {QStringLiteral("name"), model.name},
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

void Backend::refreshOllamaModels()
{
    ollama_.listModels([this](const QVector<OllamaModel> &models, const QString &error) {
        if (!error.isEmpty()) {
            ollamaStatus_ = error;
            emit settingsChanged();
            return;
        }
        assignOllamaModels(models);
        setStatus(ollamaStatus_);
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

void Backend::pullOllamaModel(const QString &model)
{
    setStatus(QStringLiteral("Downloading %1 through Ollama.").arg(model));
    ollama_.pull(model, [this](const QString &status, qint64 completed, qint64 total) {
                    if (total > 0)
                        setStatus(QStringLiteral("%1 %2/%3").arg(status).arg(completed).arg(total));
                },
                [this](bool ok, const QString &error) {
                    setStatus(ok ? QStringLiteral("Ollama model download finished.") : error);
                    refreshOllamaModels();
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
    const QUrl url(QStringLiteral("https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-%1.bin").arg(name));
    const QString destination = WhisperEngine::modelDirectory() + QStringLiteral("/ggml-%1.bin").arg(name);
    const QString partialPath = destination + QStringLiteral(".partial");
    setStatus(name == QStringLiteral("base.en")
                  ? QStringLiteral("Downloading ggml-base.en.bin (%1 bytes, measured from Hugging Face on 2026-12-08).")
                        .arg(WhisperEngine::knownBaseEnglishBytes())
                  : QStringLiteral("Downloading ggml-%1.bin from the whisper.cpp model repository.").arg(name));
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("InterviewCopilot/0.1"));
    request.setTransferTimeout(0);
    auto *file = new QFile(partialPath, this);
    if (!file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        delete file;
        setStatus(QStringLiteral("Could not create %1.").arg(partialPath));
        return;
    }
    auto *reply = http_.get(request);
    connect(reply, &QNetworkReply::readyRead, this, [reply, file] { file->write(reply->readAll()); });
    connect(reply, &QNetworkReply::downloadProgress, this, [this, name](qint64 received, qint64 total) {
        setStatus(total > 0 ? QStringLiteral("Downloading ggml-%1.bin: %2 of %3 bytes.").arg(name).arg(received).arg(total)
                            : QStringLiteral("Downloading ggml-%1.bin: %2 bytes.").arg(name).arg(received));
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, file, destination, partialPath, name] {
        file->write(reply->readAll());
        file->close();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString error = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
        const qint64 bytes = file->size();
        reply->deleteLater();
        file->deleteLater();
        if (!error.isEmpty() || status >= 400 || bytes < 1000000) {
            QFile::remove(partialPath);
            setStatus(QStringLiteral("The Whisper model download failed (%1, HTTP %2, %3 bytes). Choose the file with the system dialog instead.")
                          .arg(error.isEmpty() ? QStringLiteral("incomplete response") : error)
                          .arg(status)
                          .arg(bytes));
            return;
        }
        QFile::remove(destination);
        if (!QFile::rename(partialPath, destination)) {
            setStatus(QStringLiteral("The download finished, but it could not be moved into place."));
            return;
        }
        db_->setPreference(QStringLiteral("whisper.modelPath"), destination);
        whisperStatus_ = QStringLiteral("Saved %1 (%2 bytes). CPU transcription. CUDA is not compiled into this build.").arg(name).arg(bytes);
        setStatus(whisperStatus_);
        emit settingsChanged();
    });
}

void Backend::chooseLocalFile(const QString &title, const QString &directory, const QString &filter,
                              const std::function<void(const QString &)> &apply)
{
    auto *process = new QProcess(this);
    process->setProgram(QStringLiteral("kdialog"));
    process->setArguments({QStringLiteral("--title"), title, QStringLiteral("--getopenfilename"), directory, filter});
    connect(process, &QProcess::finished, this, [this, process, apply](int code, QProcess::ExitStatus status) {
        const QString path = QString::fromUtf8(process->readAllStandardOutput()).trimmed();
        const QString error = QString::fromUtf8(process->readAllStandardError()).trimmed();
        process->deleteLater();
        if (status != QProcess::NormalExit) {
            setStatus(QStringLiteral("The system file dialog did not start."));
            return;
        }
        if (code != 0 || path.isEmpty()) {
            if (!error.isEmpty() && code != 1)
                setStatus(error);
            return;
        }
        apply(path);
    });
    process->start();
    if (!process->waitForStarted(1500)) {
        process->deleteLater();
        setStatus(QStringLiteral("KDE's file dialog (kdialog) is not available."));
    }
}

void Backend::chooseResumeFile()
{
    const QString start = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    chooseLocalFile(QStringLiteral("Upload resume"), start,
                    QStringLiteral("Resumes (*.pdf *.docx *.txt *.md *.markdown)"),
                    [this](const QString &path) { importResume(path); });
}

void Backend::chooseWhisperFile()
{
    chooseLocalFile(QStringLiteral("Choose a Whisper model"),
                    QStandardPaths::writableLocation(QStandardPaths::DownloadLocation),
                    QStringLiteral("Whisper models (*.bin)"),
                    [this](const QString &path) {
                        importWhisperModel(path);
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

void Backend::loadWhisperModel()
{
    QString error;
    const QString path = preference(QStringLiteral("whisper.modelPath"));
    if (whisper_.load(path, &error))
        whisperStatus_ = QStringLiteral("Loaded %1 on the CPU. The NVIDIA driver is separate from this build, and nvcc is not installed, so CUDA stays off.")
                             .arg(QFileInfo(path).fileName());
    else
        whisperStatus_ = error;
    setStatus(whisperStatus_);
    emit settingsChanged();
}

QUrl Backend::downloadsDirectory() const
{
    return QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
}

void Backend::startPracticeListening()
{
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
    whisperSamples_.clear();
    sessionState_ = QStringLiteral("listening");
    overlayOpen_ = false;
    QString error;
    const QString path = preference(QStringLiteral("whisper.modelPath"));
    if (!path.isEmpty())
        whisper_.load(path, &error);
    audio_->start(audioDevice_);
    if (!whisper_.loaded()) {
        whisperStatus_ = error.isEmpty()
                             ? QStringLiteral("No Whisper model is loaded. The meter can still move.")
                             : error;
        setStatus(QStringLiteral("Microphone is on. Whisper has no model yet, so words will not appear. Use Choose model file and pick a ggml .bin, such as the one in Downloads."));
    } else {
        whisperStatus_ = QStringLiteral("Listening with %1 on the CPU.").arg(QFileInfo(path).fileName());
        setStatus(QStringLiteral("Listening. Prepared answers update from the local library and do not need Ollama. Whisper on the CPU can take a moment after you stop talking."));
    }
    emit sessionChanged();
    emit settingsChanged();
}

void Backend::stopPracticeListening()
{
    practiceListening_ = false;
    if (sessionId_ == 0)
        audio_->stop();
    sessionState_ = QStringLiteral("ready");
    setStatus(QStringLiteral("Practice listening stopped."));
    emit sessionChanged();
}

void Backend::startAudioTest()
{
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
    const QString local = path == QStringLiteral("example") ? exampleRecordingPath()
                         : QUrl(path).isLocalFile() ? QUrl(path).toLocalFile()
                                                    : path;
    QFile file(local);
    if (!file.open(QIODevice::ReadOnly)) {
        setStatus(QStringLiteral("The WAV file could not be opened."));
        return;
    }
    const QByteArray data = file.readAll();
    if (data.size() < 44 || !data.startsWith("RIFF") || !data.mid(8, 4).startsWith("WAVE")) {
        setStatus(QStringLiteral("That file is not a PCM WAV."));
        return;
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
    int channels = 1;
    int rate = 16000;
    int bits = 16;
    int dataOffset = 12;
    while (dataOffset + 8 < data.size()) {
        const QByteArray id = data.mid(dataOffset, 4);
        const quint32 size = read32(data, dataOffset + 4);
        if (id == "fmt " && dataOffset + 24 <= data.size()) {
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
    if (bits != 16 || replayPcm_.isEmpty()) {
        setStatus(QStringLiteral("The replay test needs 16-bit PCM audio."));
        return;
    }
    replayRate_ = rate;
    replayChannels_ = qMax(1, channels);
    replayOffset_ = 0;
    audioFrameCount_ = 0;
    whisperSamples_.clear();
    reloadQuestions();
    if (sessionId_ == 0)
        sessionState_ = QStringLiteral("replaying");
    if (!replayTimer_) {
        replayTimer_ = new QTimer(this);
        connect(replayTimer_, &QTimer::timeout, this, [this] {
            const int bytesPerFrame = 2 * replayChannels_;
            const int frames = qMax(1, replayRate_ / 10);
            const int bytes = frames * bytesPerFrame;
            if (replayOffset_ >= replayPcm_.size()) {
                replayTimer_->stop();
                audio_->stopPlayback();
                examplePlayback_ = QStringLiteral("stopped");
                transcribeWindow();
                if (sessionId_ == 0)
                    sessionState_ = QStringLiteral("ready");
                setStatus(QStringLiteral("Example recording finished."));
                emit sessionChanged();
                return;
            }
            const QByteArray chunk = replayPcm_.mid(replayOffset_, bytes);
            replayOffset_ += chunk.size();
            audio_->writePlayback(chunk);
            const QByteArray mono = AudioConvert::toPcm16Mono(chunk, AudioFormat{replayRate_, replayChannels_}, 16000);
            const auto *samples = reinterpret_cast<const qint16 *>(mono.constData());
            for (int i = 0; i < mono.size() / 2; ++i)
                whisperSamples_.push_back(samples[i] / 32768.f);
            if (whisperSamples_.size() > 16000 * 30)
                whisperSamples_.remove(0, whisperSamples_.size() - 16000 * 30);
            ++audioFrameCount_;
            speechDetected_ = !AudioConvert::isSilence(mono);
            if (speechDetected_ && whisperSamples_.size() > 16000 * 2)
                transcribeWindow();
            emit sessionChanged();
        });
    }
    QString error;
    whisper_.load(preference(QStringLiteral("whisper.modelPath")), &error);
    const bool playing = audio_->startPlayback(QByteArray(), replayRate_, replayChannels_);
    if (!playing)
        setStatus(QStringLiteral("The recording could not be played through the speakers or headphones."));
    else if (!whisper_.loaded())
        setStatus(QStringLiteral("Playing the example recording through the default speakers or headphones. Load a Whisper model to transcribe it."));
    else
        setStatus(QStringLiteral("Playing the example recording through the default speakers or headphones."));
    examplePlayback_ = QStringLiteral("playing");
    replayTimer_->start(100);
    emit sessionChanged();
}

void Backend::toggleExampleWav()
{
    if (examplePlayback_ == QStringLiteral("playing")) {
        if (replayTimer_)
            replayTimer_->stop();
        audio_->setPlaybackPaused(true);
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
    if (preference(QStringLiteral("ai.transcription"), QStringLiteral("whisper")) != QStringLiteral("whisper"))
        return;
    if (!whisper_.loaded() || audioTestOnly_)
        return;
    const QByteArray mono = AudioConvert::toPcm16Mono(pcm24k, AudioFormat{24000, 1}, 16000);
    const auto *samples = reinterpret_cast<const qint16 *>(mono.constData());
    for (int i = 0; i < mono.size() / 2; ++i)
        whisperSamples_.push_back(samples[i] / 32768.f);
    if (whisperSamples_.size() > 16000 * 30)
        whisperSamples_.remove(0, whisperSamples_.size() - 16000 * 30);
    if (speechDetected_ && whisperSamples_.size() > 16000)
        transcribeWindow();
}

void Backend::transcribeWindow()
{
    if (whisperBusy_ || !whisper_.loaded() || whisperSamples_.size() < 8000)
        return;
    whisperBusy_ = true;
    transcribing_ = true;
    emit sessionChanged();
    const QVector<float> window = whisperSamples_.mid(qMax(0, whisperSamples_.size() - 16000 * 6));
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher] {
        whisperBusy_ = false;
        transcribing_ = false;
        const QString text = watcher->result().trimmed();
        watcher->deleteLater();
        if (text.isEmpty() || text.startsWith(QStringLiteral("Whisper")) || text == QStringLiteral("Not enough speech audio yet.")
            || text == QStringLiteral("Load a Whisper model before transcribing.")) {
            if (!text.isEmpty() && text != lastWhisperText_)
                whisperStatus_ = text;
            return;
        }
        if (text == lastWhisperText_)
            publishHeard(text);
        else {
            lastWhisperText_ = text;
            publishHeard(text);
            handleUtterance(text, false);
        }
        emit sessionChanged();
    });
    watcher->setFuture(QtConcurrent::run([this, window] {
        QString error;
        const QString text = whisper_.transcribe(window, &error);
        if (!error.isEmpty() && text.isEmpty())
            return error;
        return text;
    }));
}

}  // namespace ic
