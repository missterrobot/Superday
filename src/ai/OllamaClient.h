#pragma once

#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QStringList>
#include <functional>

namespace ic {

struct OllamaModel {
    QString name;
    qint64 sizeBytes = 0;
    QString parameterSize;
    QString quantization;
    QString family;
    bool remote = false;
    QStringList capabilities;
};

struct OllamaProbe {
    bool reachable = false;
    bool loopback = false;
    QString baseUrl;
    QString version;
    QString error;
    int modelCount = 0;
    qint64 latencyMs = -1;
};

class OllamaClient : public QObject {
    Q_OBJECT
public:
    explicit OllamaClient(QObject *parent = nullptr);

    bool restrictToLocal(const QString &url);
    void setBaseUrl(const QString &url);
    QString baseUrl() const { return baseUrl_; }
    static bool isLoopback(const QString &url);

    void probe(const std::function<void(OllamaProbe)> &done);
    void listModels(const std::function<void(QVector<OllamaModel>, QString)> &done);
    QNetworkReply *chat(const QString &model, const QString &instructions, const QString &user, bool jsonObject,
              const std::function<void(const QString &chunk)> &onChunk,
              const std::function<void(bool, QString, QString)> &done,
              const QJsonObject &schema = {}, int numPredict = 4096, double temperature = -1);
    void embed(const QString &model, const QString &text, const std::function<void(QVector<float>, QString)> &done);
    void embedMany(const QString &model, const QStringList &texts,
                   const std::function<void(QVector<QVector<float>>, QString)> &done);
    void pull(const QString &model, const std::function<void(QString, qint64, qint64)> &progress,
              const std::function<void(bool, QString)> &done);
    void cancel();

private:
    QUrl endpoint(const QString &path) const;

    bool localOnly_ = false;
    QNetworkAccessManager network_;
    QNetworkReply *active_ = nullptr;
    QString baseUrl_ = QStringLiteral("http://127.0.0.1:11434");
};

}  // namespace ic
