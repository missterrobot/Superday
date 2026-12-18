#pragma once

#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QWebSocket>
#include <functional>

namespace ic {

struct CompletionResult {
    bool ok = false;
    QString text;
    QString error;
    int inputTokens = 0;
    int outputTokens = 0;
    QString model;
};

class OpenAiClient : public QObject {
    Q_OBJECT
public:
    explicit OpenAiClient(QObject *parent = nullptr);

    void setApiKey(const QString &apiKey);
    bool hasApiKey() const { return !apiKey_.isEmpty(); }

    void complete(const QString &model, const QString &instructions, const QString &input,
                  const QJsonObject &schema, int maxOutputTokens,
                  const std::function<void(CompletionResult)> &done);
    void embed(const QStringList &inputs, const QString &model, const std::function<void(QVector<QVector<float>>, QString)> &done);

    void startTranscription(const QStringList &keywords, const QString &prompt);
    void appendAudioPcm16(const QByteArray &pcm16le24k);
    void commitAudio();
    void stopTranscription();

signals:
    void audioCommitted(const QString &itemId);
    void transcriptionDelta(const QString &itemId, const QString &delta);
    void transcriptionCompleted(const QString &itemId, const QString &transcript);
    void transcriptionStatus(const QString &status);
    void transcriptionFailed(const QString &message);

private:
    void sendSessionUpdate(const QStringList &keywords, const QString &prompt);

    QNetworkAccessManager network_;
    QWebSocket socket_;
    QMetaObject::Connection pendingSessionUpdate_;
    QString apiKey_;
    bool sessionReady_ = false;
    QByteArray pendingAudio_;
};

}  // namespace ic
