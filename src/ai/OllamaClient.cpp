#include "ai/OllamaClient.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkProxy>
#include <QUrl>
#include <memory>

namespace ic {

OllamaClient::OllamaClient(QObject *parent)
    : QObject(parent)
{
}

bool OllamaClient::restrictToLocal(const QString &url)
{
    const QUrl parsed(url, QUrl::StrictMode);
    if (!parsed.isValid() || !isLoopback(url) || (parsed.scheme() != "http" && parsed.scheme() != "https")
        || !parsed.userInfo().isEmpty() || parsed.hasQuery() || parsed.hasFragment()
        || (!parsed.path().isEmpty() && parsed.path() != "/"))
        return false;
    localOnly_ = true;
    network_.setProxy(QNetworkProxy::NoProxy);
    network_.setRedirectPolicy(QNetworkRequest::ManualRedirectPolicy);
    setBaseUrl(parsed.toString());
    return true;
}

void OllamaClient::setBaseUrl(const QString &url)
{
    QString trimmed = url.trimmed();
    while (trimmed.endsWith(QLatin1Char('/')))
        trimmed.chop(1);
    if (trimmed.isEmpty())
        trimmed = QStringLiteral("http://127.0.0.1:11434");
    baseUrl_ = trimmed;
}

bool OllamaClient::isLoopback(const QString &url)
{
    const QString host = QUrl(url).host().toLower();
    return host == QStringLiteral("127.0.0.1") || host == QStringLiteral("localhost") || host == QStringLiteral("::1");
}

QUrl OllamaClient::endpoint(const QString &path) const
{
    return QUrl(baseUrl_ + path);
}

void OllamaClient::cancel()
{
    if (active_) {
        active_->abort();
        active_ = nullptr;
    }
}

void OllamaClient::probe(const std::function<void(OllamaProbe)> &done)
{
    OllamaProbe result;
    result.baseUrl = baseUrl_;
    result.loopback = isLoopback(baseUrl_);
    const QUrl url = endpoint(QStringLiteral("/api/version"));
    if (!url.isValid() || (url.scheme() != QStringLiteral("http") && url.scheme() != QStringLiteral("https"))) {
        result.error = QStringLiteral("The Ollama address must be an http or https URL.");
        done(result);
        return;
    }
    QElapsedTimer timer;
    timer.start();
    auto *reply = network_.get(QNetworkRequest(url));
    active_ = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, timer, done, result]() mutable {
        if (active_ == reply)
            active_ = nullptr;
        result.latencyMs = timer.elapsed();
        const auto body = reply->readAll();
        const auto error = reply->error();
        reply->deleteLater();
        if (error != QNetworkReply::NoError) {
            result.error = QStringLiteral("Ollama is not reachable at %1.").arg(result.baseUrl);
            done(result);
            return;
        }
        const auto obj = QJsonDocument::fromJson(body).object();
        result.version = obj.value(QStringLiteral("version")).toString();
        if (result.version.isEmpty()) {
            result.error = QStringLiteral("The server responded, but it did not return an Ollama version.");
            done(result);
            return;
        }
        result.reachable = true;
        auto *tags = network_.get(QNetworkRequest(endpoint(QStringLiteral("/api/tags"))));
        connect(tags, &QNetworkReply::finished, this, [tags, done, result]() mutable {
            const auto tagBody = tags->readAll();
            tags->deleteLater();
            const auto models = QJsonDocument::fromJson(tagBody).object().value(QStringLiteral("models")).toArray();
            result.modelCount = models.size();
            done(result);
        });
    });
}

void OllamaClient::listModels(const std::function<void(QVector<OllamaModel>, QString)> &done)
{
    QNetworkRequest tags(endpoint(QStringLiteral("/api/tags")));
    if (localOnly_)
        tags.setTransferTimeout(5000);
    auto *reply = network_.get(tags);
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        const auto body = reply->readAll();
        const bool failed = reply->error() != QNetworkReply::NoError;
        reply->deleteLater();
        if (failed) {
            done({}, QStringLiteral("Could not list Ollama models."));
            return;
        }
        QVector<OllamaModel> models;
        for (const auto &value : QJsonDocument::fromJson(body).object().value(QStringLiteral("models")).toArray()) {
            const auto obj = value.toObject();
            OllamaModel model;
            model.name = obj.value(QStringLiteral("name")).toString();
            model.sizeBytes = obj.value(QStringLiteral("size")).toVariant().toLongLong();
            const auto details = obj.value(QStringLiteral("details")).toObject();
            model.parameterSize = details.value(QStringLiteral("parameter_size")).toString();
            model.quantization = details.value(QStringLiteral("quantization_level")).toString();
            model.family = details.value(QStringLiteral("family")).toString();
            model.remote = obj.contains(QStringLiteral("remote_host")) || obj.contains(QStringLiteral("remote_model"));
            for (const auto &capability : obj.value(QStringLiteral("capabilities")).toArray())
                model.capabilities.push_back(capability.toString());
            models.push_back(model);
        }
        done(models, {});
    });
}

namespace {

void takeOllamaContent(QByteArray *buffer, QString *text, QString *thinking, bool flushRemainder,
                       const std::function<void(const QString &)> &onChunk)
{
    auto apply = [&](const QByteArray &line) {
        const auto message = QJsonDocument::fromJson(line).object().value(QStringLiteral("message")).toObject();
        const QString thought = message.value(QStringLiteral("thinking")).toString();
        if (!thought.isEmpty())
            thinking->append(thought);
        const QString chunk = message.value(QStringLiteral("content")).toString();
        if (chunk.isEmpty())
            return;
        text->append(chunk);
        if (onChunk)
            onChunk(chunk);
    };
    while (true) {
        const int newline = buffer->indexOf('\n');
        if (newline < 0)
            break;
        const QByteArray line = buffer->left(newline);
        buffer->remove(0, newline + 1);
        if (!line.trimmed().isEmpty())
            apply(line);
    }
    if (flushRemainder && !buffer->trimmed().isEmpty()) {
        apply(*buffer);
        buffer->clear();
    }
}

}  // namespace

QNetworkReply *OllamaClient::chat(const QString &model, const QString &instructions, const QString &user, bool jsonObject,
                        const std::function<void(const QString &chunk)> &onChunk,
                        const std::function<void(bool, QString, QString)> &done,
                        const QJsonObject &schema, int numPredict, double temperature)
{
    QJsonObject body{
        {QStringLiteral("model"), model},
        {QStringLiteral("stream"), true},
        {QStringLiteral("think"), false},
        {QStringLiteral("messages"), QJsonArray{
            QJsonObject{{QStringLiteral("role"), QStringLiteral("system")}, {QStringLiteral("content"), instructions}},
            QJsonObject{{QStringLiteral("role"), QStringLiteral("user")}, {QStringLiteral("content"), user}},
        }},
    };
    if (!schema.isEmpty())
        body.insert(QStringLiteral("format"), schema);
    else if (jsonObject)
        body.insert(QStringLiteral("format"), QStringLiteral("json"));
    if (jsonObject || !schema.isEmpty() || numPredict != 4096 || temperature >= 0.0) {
        QJsonObject options{{QStringLiteral("num_predict"), qBound(128, numPredict, 4096)}};
        if (temperature >= 0.0)
            options.insert(QStringLiteral("temperature"), temperature);
        body.insert(QStringLiteral("options"), options);
    }
    QNetworkRequest request(endpoint(QStringLiteral("/api/chat")));
    if (localOnly_) {
        request.setTransferTimeout(120000);
        auto options = body.value("options").toObject();
        options["num_ctx"] = 8192;
        body["options"] = options;
        body["keep_alive"] = 0;
    }
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    auto *reply = network_.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    active_ = reply;
    auto *buffer = new QByteArray;
    auto *text = new QString;
    auto *thinking = new QString;
    connect(reply, &QNetworkReply::readyRead, this, [reply, buffer, text, thinking, onChunk] {
        buffer->append(reply->readAll());
        takeOllamaContent(buffer, text, thinking, false, onChunk);
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, buffer, text, thinking, onChunk, done] {
        if (active_ == reply)
            active_ = nullptr;
        const bool aborted = reply->error() == QNetworkReply::OperationCanceledError;
        if (!aborted) {
            buffer->append(reply->readAll());
            takeOllamaContent(buffer, text, thinking, true, onChunk);
        }
        const bool failed = reply->error() != QNetworkReply::NoError && !aborted;
        const QString error = failed ? reply->errorString() : QString();
        reply->deleteLater();
        const QString output = *text;
        const bool thoughtOnly = output.trimmed().isEmpty() && !thinking->trimmed().isEmpty();
        delete buffer;
        delete text;
        delete thinking;
        if (aborted)
            done(false, output, QStringLiteral("The Ollama request was cancelled."));
        else if (failed)
            done(false, output, error);
        else if (thoughtOnly)
            done(false, {}, QStringLiteral("Ollama returned reasoning and no answer."));
        else
            done(true, output, {});
    });
    return reply;
}

void OllamaClient::embed(const QString &model, const QString &text, const std::function<void(QVector<float>, QString)> &done)
{
    embedMany(model, {text}, [done](const QVector<QVector<float>> &vectors, const QString &error) {
        if (!error.isEmpty() || vectors.isEmpty())
            done({}, error.isEmpty() ? QStringLiteral("Ollama did not return an embedding.") : error);
        else
            done(vectors.first(), {});
    });
}

void OllamaClient::embedMany(const QString &model, const QStringList &texts,
                             const std::function<void(QVector<QVector<float>>, QString)> &done)
{
    QJsonArray input;
    for (const auto &text : texts)
        input.push_back(text);
    const QJsonObject body{{QStringLiteral("model"), model}, {QStringLiteral("input"), input}};
    QNetworkRequest request(endpoint(QStringLiteral("/api/embed")));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    auto *reply = network_.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        const auto payload = reply->readAll();
        const bool failed = reply->error() != QNetworkReply::NoError;
        reply->deleteLater();
        if (failed) {
            done({}, QStringLiteral("Ollama did not return an embedding."));
            return;
        }
        const auto vectors = QJsonDocument::fromJson(payload).object().value(QStringLiteral("embeddings")).toArray();
        if (vectors.isEmpty()) {
            done({}, QStringLiteral("The embedding response did not include a vector."));
            return;
        }
        QVector<QVector<float>> all;
        for (const auto &row : vectors) {
            QVector<float> vector;
            for (const auto &value : row.toArray())
                vector.push_back(float(value.toDouble()));
            if (!vector.isEmpty())
                all.push_back(vector);
        }
        done(all, {});
    });
}

void OllamaClient::pull(const QString &model, const std::function<void(QString, qint64, qint64)> &progress,
                        const std::function<void(bool, QString)> &done)
{
    const QJsonObject body{{QStringLiteral("model"), model}, {QStringLiteral("stream"), true}};
    QNetworkRequest request(endpoint(QStringLiteral("/api/pull")));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    auto *reply = network_.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    // Live answer cancellation applies to inference, independently of model downloads.
    struct PullStream {
        QByteArray buffer;
        QString error;
        bool succeeded = false;
    };
    const auto stream = std::make_shared<PullStream>();
    const auto readProgress = [reply, stream, progress](bool finished) {
        stream->buffer.append(reply->readAll());
        if (finished && !stream->buffer.endsWith('\n'))
            stream->buffer.append('\n');
        for (qsizetype newline = stream->buffer.indexOf('\n'); newline >= 0; newline = stream->buffer.indexOf('\n')) {
            const auto obj = QJsonDocument::fromJson(stream->buffer.left(newline)).object();
            stream->buffer.remove(0, newline + 1);
            const QString error = obj.value(QStringLiteral("error")).toString();
            if (!error.isEmpty())
                stream->error = error;
            const QString status = obj.value(QStringLiteral("status")).toString();
            if (status == QStringLiteral("success"))
                stream->succeeded = true;
            else if (!status.isEmpty() && progress)
                progress(status, obj.value(QStringLiteral("completed")).toVariant().toLongLong(),
                         obj.value(QStringLiteral("total")).toVariant().toLongLong());
        }
    };
    connect(reply, &QNetworkReply::readyRead, this, [readProgress] { readProgress(false); });
    connect(reply, &QNetworkReply::finished, this, [reply, stream, readProgress, done] {
        readProgress(true);
        QString error = stream->error;
        if (error.isEmpty() && reply->error() != QNetworkReply::NoError)
            error = reply->errorString();
        if (error.isEmpty() && !stream->succeeded)
            error = QStringLiteral("Ollama closed the download before confirming it was complete.");
        reply->deleteLater();
        done(error.isEmpty(), error);
    });
}

}  // namespace ic
