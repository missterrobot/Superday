#pragma once
#include "ai/OllamaClient.h"
#include "debrief/Debrief.h"
#include <QObject>

namespace ic
{
class Backend;
class TrackerStore;

class DebriefController final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap view READ view NOTIFY viewChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString preview READ preview NOTIFY changed)
    Q_PROPERTY(qint64 meeting READ meeting NOTIFY changed)
  public:
    explicit DebriefController(Backend *b);
    void initialize();
    QVariantMap view() const { return view_; }
    bool busy() const { return busy_; }
    QString status() const { return status_; }
    QString preview() const { return preview_; }
    qint64 meeting() const { return meeting_; }
    Q_INVOKABLE bool open(qint64 meeting);
    Q_INVOKABLE void close();
    Q_INVOKABLE void local();
    Q_INVOKABLE void previewCloud();
    Q_INVOKABLE void approveCloud();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE bool review(const QString &action, const QVariantMap &fields);
    Q_INVOKABLE bool updateTask(qint64 meeting, const QString &key, const QString &action);
  signals:
    void viewChanged();
    void changed();

  private:
    Backend *b;
    TrackerStore &store();
    OllamaClient local_;
    DebriefInput input_;
    QVariantMap view_;
    QList<QList<int>> sections_;
    QList<QVariantList> parts_;
    QString status_, preview_, model_, subject_;
    qint64 meeting_ = 0, profile_ = 0, app_ = 0;
    int generation_ = 0;
    bool busy_ = false, cloud_ = false;
    bool current() const;
    bool reload();
    bool ready();
    void begin(bool cloud);
    void next(int serial);
    void stop(const QString &message);
    void finish();
};
} // namespace ic
