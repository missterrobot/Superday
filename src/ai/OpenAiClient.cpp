#include "ai/OpenAiClient.h"

#include <algorithm>

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>

namespace ic {
namespace {

QString outputText(const QJsonObject &response)
{
    const auto output = response.value(QStringLiteral("output")).toArray();
    for (const auto &item : output) {
        const auto obj = item.toObject();
        if (obj.value(QStringLiteral("type")).toString() != QStringLiteral("message"))
            continue;
        for (const auto &part : obj.value(QStringLiteral("content")).toArray()) {
            const auto content = part.toObject();
            if (content.value(QStringLiteral("type")).toString() == QStringLiteral("output_text"))
                return content.value(QStringLiteral("text")).toString();
        }
    }
    return {};
}

}  // namespace

OpenAiClient::OpenAiClient(QObject *parent)
    : QObject(parent)
{
    connect(&socket_, &QWebSocket::connected, this, [this] {
        emit transcriptionStatus(QStringLiteral("connected"));
    });
    connect(&socket_, &QWebSocket::disconnected, this, [this] {
        sessionReady_ = false;
        emit transcriptionStatus(QStringLiteral("disconnected"));
    });
    connect(&socket_, &QWebSocket::textMessageReceived, this, [this](const QString &message) {
        const auto obj = QJsonDocument::fromJson(message.toUtf8()).object();
        const auto type = obj.value(QStringLiteral("type")).toString();
        if (type == QStringLiteral("session.updated")) {
            sessionReady_ = true;
            emit transcriptionStatus(QStringLiteral("listening"));
        } else if (type == QStringLiteral("input_audio_buffer.committed")) {
            emit audioCommitted(obj.value(QStringLiteral("item_id")).toString());
        } else if (type == QStringLiteral("conversation.item.input_audio_transcription.delta")) {
            emit transcriptionDelta(obj.value(QStringLiteral("item_id")).toString(),
                                    obj.value(QStringLiteral("delta")).toString());
        } else if (type == QStringLiteral("conversation.item.input_audio_transcription.completed")) {
            emit transcriptionCompleted(obj.value(QStringLiteral("item_id")).toString(),
                                        obj.value(QStringLiteral("transcript")).toString());
        } else if (type == QStringLiteral("error")
                   || type == QStringLiteral("conversation.item.input_audio_transcription.failed")) {
            const auto err = obj.value(QStringLiteral("error")).toObject();
            emit transcriptionFailed(err.value(QStringLiteral("message")).toString(message.left(300)));
        }
    });
    connect(&socket_, &QWebSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        emit transcriptionFailed(socket_.errorString());
    });
}

void OpenAiClient::setApiKey(const QString &apiKey)
{
    apiKey_ = apiKey.trimmed();
}

void OpenAiClient::complete(const QString &model, const QString &instructions, const QString &input,
                            const QJsonObject &schema, int maxOutputTokens,
                            const std::function<void(CompletionResult)> &done)
{
    CompletionResult result;
    result.model = model;
    if (apiKey_.isEmpty()) {
        result.error = QStringLiteral("Add an OpenAI API key in Settings. Usage is billed by OpenAI, separately from ChatGPT.");
        done(result);
        return;
    }
    QJsonObject body{
        {QStringLiteral("model"), model},
        {QStringLiteral("store"), false},
        {QStringLiteral("instructions"), instructions},
        {QStringLiteral("input"), input},
        {QStringLiteral("max_output_tokens"), maxOutputTokens},
        {QStringLiteral("reasoning"), QJsonObject{{QStringLiteral("effort"), QStringLiteral("low")}}},
    };
    if (!schema.isEmpty()) {
        body.insert(QStringLiteral("text"), QJsonObject{
            {QStringLiteral("format"), QJsonObject{
                {QStringLiteral("type"), QStringLiteral("json_schema")},
                {QStringLiteral("name"), schema.value(QStringLiteral("name")).toString(QStringLiteral("structured"))},
                {QStringLiteral("strict"), true},
                {QStringLiteral("schema"), schema.value(QStringLiteral("schema")).toObject()},
            }},
        });
    }
    QNetworkRequest request(QUrl(QStringLiteral("https://api.openai.com/v1/responses")));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Authorization", QByteArray("Bearer ") + apiKey_.toUtf8());
    auto *reply = network_.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [reply, done, result]() mutable {
        const auto bytes = reply->readAll();
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError && bytes.isEmpty()) {
            result.error = reply->errorString();
            done(result);
            return;
        }
        const auto obj = QJsonDocument::fromJson(bytes).object();
        if (obj.contains(QStringLiteral("error"))) {
            result.error = obj.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString();
            done(result);
            return;
        }
        result.text = outputText(obj);
        const auto usage = obj.value(QStringLiteral("usage")).toObject();
        result.inputTokens = usage.value(QStringLiteral("input_tokens")).toInt();
        result.outputTokens = usage.value(QStringLiteral("output_tokens")).toInt();
        result.ok = !result.text.isEmpty();
        if (!result.ok)
            result.error = QStringLiteral("The model response did not contain output text.");
        done(result);
    });
}

void OpenAiClient::embed(const QStringList &inputs, const QString &model,
                         const std::function<void(QVector<QVector<float>>, QString)> &done)
{
    if (apiKey_.isEmpty()) {
        done({}, QStringLiteral("An API key is required to build semantic embeddings."));
        return;
    }
    QJsonArray input;
    for (const auto &text : inputs)
        input.append(text);
    QJsonObject body{
        {QStringLiteral("model"), model},
        {QStringLiteral("input"), input},
        {QStringLiteral("encoding_format"), QStringLiteral("float")},
    };
    QNetworkRequest request(QUrl(QStringLiteral("https://api.openai.com/v1/embeddings")));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Authorization", QByteArray("Bearer ") + apiKey_.toUtf8());
    auto *reply = network_.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        const auto bytes = reply->readAll();
        const auto err = reply->errorString();
        const bool failed = reply->error() != QNetworkReply::NoError;
        reply->deleteLater();
        const auto obj = QJsonDocument::fromJson(bytes).object();
        if (failed || obj.contains(QStringLiteral("error"))) {
            done({}, obj.value(QStringLiteral("error")).toObject().value(QStringLiteral("message")).toString(err));
            return;
        }
        QVector<QPair<int, QVector<float>>> ordered;
        for (const auto &item : obj.value(QStringLiteral("data")).toArray()) {
            QVector<float> vector;
            for (const auto &value : item.toObject().value(QStringLiteral("embedding")).toArray())
                vector.push_back(float(value.toDouble()));
            ordered.push_back({item.toObject().value(QStringLiteral("index")).toInt(), vector});
        }
        std::sort(ordered.begin(), ordered.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
        QVector<QVector<float>> vectors;
        for (const auto &item : ordered)
            vectors.push_back(item.second);
        done(vectors, {});
    });
}

void OpenAiClient::sendSessionUpdate(const QStringList &keywords, const QString &prompt)
{
    QJsonArray keywordArray;
    for (const auto &keyword : keywords) {
        if (!keyword.contains(QLatin1Char('<')) && !keyword.contains(QLatin1Char('>')))
            keywordArray.append(keyword.left(80));
    }
    QJsonObject transcription{
        {QStringLiteral("model"), QStringLiteral("gpt-live-transcribe")},
        {QStringLiteral("delay"), QStringLiteral("low")},
    };
    if (!prompt.trimmed().isEmpty())
        transcription.insert(QStringLiteral("prompt"), prompt.left(1000));
    if (!keywordArray.isEmpty())
        transcription.insert(QStringLiteral("keywords"), keywordArray);
    const QJsonObject event{
        {QStringLiteral("type"), QStringLiteral("session.update")},
        {QStringLiteral("session"), QJsonObject{
            {QStringLiteral("type"), QStringLiteral("transcription")},
            {QStringLiteral("audio"), QJsonObject{
                {QStringLiteral("input"), QJsonObject{
                    {QStringLiteral("format"), QJsonObject{
                        {QStringLiteral("type"), QStringLiteral("audio/pcm")},
                        {QStringLiteral("rate"), 24000},
                    }},
                    {QStringLiteral("transcription"), transcription},
                    {QStringLiteral("turn_detection"), QJsonValue::Null},
                }},
            }},
        }},
    };
    socket_.sendTextMessage(QString::fromUtf8(QJsonDocument(event).toJson(QJsonDocument::Compact)));
}

void OpenAiClient::startTranscription(const QStringList &keywords, const QString &prompt)
{
    if (apiKey_.isEmpty()) {
        emit transcriptionFailed(QStringLiteral("An OpenAI API key is required for live transcription."));
        return;
    }
    sessionReady_ = false;
    QNetworkRequest request(QUrl(QStringLiteral("wss://api.openai.com/v1/realtime?intent=transcription")));
    request.setRawHeader("Authorization", QByteArray("Bearer ") + apiKey_.toUtf8());
    disconnect(pendingSessionUpdate_);
    pendingSessionUpdate_ = connect(&socket_, &QWebSocket::connected, this, [this, keywords, prompt] {
        sendSessionUpdate(keywords, prompt);
    }, Qt::SingleShotConnection);
    socket_.open(request);
}

void OpenAiClient::appendAudioPcm16(const QByteArray &pcm16le24k)
{
    if (socket_.state() != QAbstractSocket::ConnectedState || pcm16le24k.isEmpty())
        return;
    const QJsonObject event{
        {QStringLiteral("type"), QStringLiteral("input_audio_buffer.append")},
        {QStringLiteral("audio"), QString::fromLatin1(pcm16le24k.toBase64())},
    };
    socket_.sendTextMessage(QString::fromUtf8(QJsonDocument(event).toJson(QJsonDocument::Compact)));
}

void OpenAiClient::commitAudio()
{
    if (socket_.state() != QAbstractSocket::ConnectedState)
        return;
    const QJsonObject event{{QStringLiteral("type"), QStringLiteral("input_audio_buffer.commit")}};
    socket_.sendTextMessage(QString::fromUtf8(QJsonDocument(event).toJson(QJsonDocument::Compact)));
}

void OpenAiClient::stopTranscription()
{
    disconnect(pendingSessionUpdate_);
    sessionReady_ = false;
    if (socket_.state() != QAbstractSocket::UnconnectedState)
        socket_.abort();
}

}  // namespace ic
