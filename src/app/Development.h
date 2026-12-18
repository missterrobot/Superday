#pragma once

#include "development/DevelopmentChecks.h"
#include <QObject>
#include <QTimer>

namespace ic {
class Backend;

class Development : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList script READ script NOTIFY scriptChanged)
    Q_PROPERTY(QVariantList recordings READ recordings NOTIFY recordingsChanged)
    Q_PROPERTY(bool listening READ listening NOTIFY scriptChanged)
    Q_PROPERTY(QString unmatched READ unmatched NOTIFY scriptChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY recordingsChanged)
    Q_PROPERTY(QString progress READ progress NOTIFY recordingsChanged)
    Q_PROPERTY(QString folder READ folder NOTIFY folderChanged)
public:
    explicit Development(Backend *backend);
    QVariantList script() const;
    QVariantList recordings() const;
    bool listening() const { return listening_; }
    QString unmatched() const { return unmatched_; }
    bool playing() const { return current_ >= 0; }
    QString progress() const;
    QString folder() const;
    Q_INVOKABLE void chooseFolder();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void copyScript();
    Q_INVOKABLE void resetResults();
    Q_INVOKABLE void startZoom();
    Q_INVOKABLE void play(int first, int last);
    Q_INVOKABLE void stop();
    void sessionEnded();
    void heardSpeech(const QString &text);
    void questionCommitted(bool recovered);
    void playbackEnded();

signals:
    void scriptChanged();
    void recordingsChanged();
    void folderChanged();

private:
    struct Result {
        QString state;
        QString heard;
        QString answer;
        QString source;
        QString reason;
        int attempt = 0;
        QString matched;
    };
    Backend *backend_;
    QVector<DevelopmentCase> script_;
    const QVector<DevelopmentCase> clips_ = followUpCases();
    QVector<Result> zoomResults_;
    QVector<Result> clipResults_;
    bool initialized_ = false;
    bool listening_ = false;
    bool startedSession_ = false;
    QString unmatched_;
    int pendingZoomRow_ = -1;
    int nextZoomRow_ = -1;
    bool recovered_ = false;
    QString previousDevice_;
    int serial_ = 0;
    int lastRevision_ = 0;
    int current_ = -1;
    int last_ = -1;
    QTimer deadline_;
    void setFolder(const QString &path);
    void startClip();
    void finishClip();
    void observeAnswer();
    void grade(int index, bool recording);
    QVariantList rows(const QVector<DevelopmentCase> &cases, const QVector<Result> &results) const;
};
} // namespace ic
