#include "ai/OllamaClient.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QUrl>

namespace ic {

OllamaClient::OllamaClient(QObject *parent)
    : QObject(parent)
{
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
    auto *reply = network_.get(QNetworkRequest(endpoint(QStringLiteral("/api/tags"))));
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

void takeOllamaContent(QByteArray *buffer, QString *text, bool flushRemainder,
                       const std::function<void(const QString &)> &onChunk)
{
    auto apply = [&](const QByteArray &line) {
        const auto obj = QJsonDocument::fromJson(line).object();
        const QString chunk = obj.value(QStringLiteral("message")).toObject().value(QStringLiteral("content")).toString();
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

void OllamaClient::chat(const QString &model, const QString &instructions, const QString &user, bool jsonObject,
                        const std::function<void(const QString &chunk)> &onChunk,
                        const std::function<void(bool, QString, QString)> &done,
                        const QJsonObject &schema, int numPredict)
{
    QJsonObject body{
        {QStringLiteral("model"), model},
        {QStringLiteral("stream"), true},
        {QStringLiteral("messages"), QJsonArray{
            QJsonObject{{QStringLiteral("role"), QStringLiteral("system")}, {QStringLiteral("content"), instructions}},
            QJsonObject{{QStringLiteral("role"), QStringLiteral("user")}, {QStringLiteral("content"), user}},
        }},
    };
    if (!schema.isEmpty())
        body.insert(QStringLiteral("format"), schema);
    else if (jsonObject)
        body.insert(QStringLiteral("format"), QStringLiteral("json"));
    if (jsonObject || !schema.isEmpty())
        body.insert(QStringLiteral("options"), QJsonObject{{QStringLiteral("num_predict"), qBound(128, numPredict, 4096)}});
    QNetworkRequest request(endpoint(QStringLiteral("/api/chat")));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    auto *reply = network_.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    active_ = reply;
    auto *buffer = new QByteArray;
    auto *text = new QString;
    connect(reply, &QNetworkReply::readyRead, this, [reply, buffer, text, onChunk] {
        buffer->append(reply->readAll());
        takeOllamaContent(buffer, text, false, onChunk);
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, buffer, text, onChunk, done] {
        if (active_ == reply)
            active_ = nullptr;
        buffer->append(reply->readAll());
        takeOllamaContent(buffer, text, true, onChunk);
        const bool aborted = reply->error() == QNetworkReply::OperationCanceledError;
        const bool failed = reply->error() != QNetworkReply::NoError && !aborted;
        const QString error = failed ? reply->errorString() : QString();
        reply->deleteLater();
        const QString output = *text;
        delete buffer;
        delete text;
        if (aborted)
            done(false, output, QStringLiteral("The Ollama request was cancelled."));
        else if (failed)
            done(false, output, error);
        else
            done(true, output, {});
    });
}

void OllamaClient::embed(const QString &model, const QString &text, const std::function<void(QVector<float>, QString)> &done)
{
    const QJsonObject body{{QStringLiteral("model"), model}, {QStringLiteral("input"), text}};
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
        QVector<float> vector;
        for (const auto &value : vectors.first().toArray())
            vector.push_back(float(value.toDouble()));
        done(vector, {});
    });
}

void OllamaClient::pull(const QString &model, const std::function<void(QString, qint64, qint64)> &progress,
                        const std::function<void(bool, QString)> &done)
{
    const QJsonObject body{{QStringLiteral("name"), model}, {QStringLiteral("stream"), true}};
    QNetworkRequest request(endpoint(QStringLiteral("/api/pull")));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    auto *reply = network_.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    active_ = reply;
    auto *buffer = new QByteArray;
    connect(reply, &QNetworkReply::readyRead, this, [reply, buffer, progress] {
        buffer->append(reply->readAll());
        while (true) {
            const int newline = buffer->indexOf('\n');
            if (newline < 0)
                break;
            const auto line = buffer->left(newline);
            buffer->remove(0, newline + 1);
            const auto obj = QJsonDocument::fromJson(line).object();
            if (progress)
                progress(obj.value(QStringLiteral("status")).toString(),
                         obj.value(QStringLiteral("completed")).toVariant().toLongLong(),
                         obj.value(QStringLiteral("total")).toVariant().toLongLong());
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, buffer, done] {
        if (active_ == reply)
            active_ = nullptr;
        const bool ok = reply->error() == QNetworkReply::NoError;
        const QString error = ok ? QString() : reply->errorString();
        reply->deleteLater();
        delete buffer;
        done(ok, error);
    });
}

}  // namespace ic
