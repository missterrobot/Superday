#pragma once
#include "persistence/TrackerStore.h"
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QSet>

class QNetworkReply;

namespace ic
{
class Backend;
class OpportunityTracker : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap view READ view NOTIFY changed)
    Q_PROPERTY(bool busy MEMBER busy_ NOTIFY busyChanged)
    Q_PROPERTY(qint64 focusId MEMBER focusId_ NOTIFY focusChanged)
    Q_PROPERTY(qint64 nextMeeting MEMBER nextMeeting_ NOTIFY changed)
    Q_PROPERTY(bool linkSession MEMBER linkSession_ NOTIFY changed)
  public:
    OpportunityTracker(Backend *owner, Database &db);
    void initialize();
    InterviewVault &vault() { return store_.vault; }
    bool canLink() const { return app_ && linkSession_ && !view_["current"].toMap()["archived"].toBool(); }
    QVariantMap view() const { return view_; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool track();
    Q_INVOKABLE bool selectApplication(qint64 id);
    Q_INVOKABLE bool editApplication(const QString &stage, const QString &round, bool archived);
    Q_INVOKABLE void openTalk(qint64 id);
    Q_INVOKABLE void suggest(bool includeResume, const QString &takeaway);
    Q_INVOKABLE void cancelSuggestions();
    Q_INVOKABLE bool review(const QVariantList &items, bool dismiss);
    Q_INVOKABLE bool unlock(const QString &phrase);
    Q_INVOKABLE bool ensureStorage();
    Q_INVOKABLE qint64 saveMeeting(const QVariantMap &meeting);
    Q_INVOKABLE bool changeItem(qint64 key, const QString &action);
    Q_INVOKABLE bool meetingState(qint64 id, const QString &state, qint64 end);
    Q_INVOKABLE bool linkExisting(qint64 meeting, qint64 session);
    Q_INVOKABLE void prepareSession(qint64 id);
    Q_INVOKABLE bool deleteMeeting(qint64 meeting);
    Q_INVOKABLE bool updateTask(qint64 id, const QString &state, qint64 due);
    Q_INVOKABLE bool dismissReminder(const QVariantMap &task);
    Q_INVOKABLE bool saveDraft(qint64 id, const QString &subject, const QString &body, bool copy, const QString &to);
    Q_INVOKABLE QVariantList thankYouTopics(qint64 meeting);
    Q_INVOKABLE QString thankYouBody(qint64 id, const QString &topic);
    bool prepareStart(bool development, bool retain);
    TrackerStore::TranscriptSession startTranscript(bool both, int days);
    bool begin(qint64 session, bool development);
    bool end(qint64 session);
    QString encodeNote(qint64 session, const QString &text) const;
    QString decodeNote(qint64 session, const QString &text) const;
  signals:
    void changed();
    void busyChanged();
    void focusChanged();
    void reminder();

  private:
    friend class CalendarController;
    friend class DebriefController;
    Backend *b;
    TrackerStore store_;
    QVariantMap view_;
    qint64 app_ = 0;
    qint64 focusId_ = 0;
    qint64 nextMeeting_ = 0;
    qint64 linkedSession_ = 0;
    qint64 lastProfile_ = 0, lastJob_ = 0;
    bool busy_ = false;
    bool linkSession_ = true;
    int request_ = 0;
    QPointer<QNetworkReply> localRequest_;
    QTimer clock_;
    QSet<QString> notified_;
    bool run(const std::function<void()> &action, bool reload = true);
    void checkReminders();
    void requirePrivate();
};
} // namespace ic
