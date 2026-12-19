#pragma once

#include "persistence/Database.h"
#include "debrief/Debrief.h"
#include "debrief/RoundBrief.h"
#include "security/InterviewVault.h"
#include <QSqlQuery>
#include <functional>

namespace ic
{

struct TrackerError {
    QString message;
};

// Caller supplies the current profile. Cross-profile keys are rejected on writes.
class TrackerStore
{
  public:
    explicit TrackerStore(Database &db) : vault(db), db_(db) {}
    static bool migrate(QSqlDatabase db, QString &error);
    static bool migrateCalendar(QSqlDatabase db, QString &error);
    static bool migratePlanner(QSqlDatabase db, QString &error);
    static bool migrateGoogleAccounts(QSqlDatabase db, QString &error);
    // Positive keys are interviews. Negative keys identify independent calendar entries.
    qint64 saveItem(qint64 profile, const QVariantMap &data);
    void removeItem(qint64 profile, qint64 key);
    void completeItem(qint64 profile, qint64 key, bool done);
    QVariantMap preparePost(qint64 profile, qint64 key, const QString &subject);
    QVariantMap eventReference(qint64 profile, qint64 key) const;
    void confirmPost(qint64 profile, qint64 key, const QString &subject, const QVariantMap &event);
    QString calendarSlot(qint64 profile) const;
    QStringList calendarSlots(qint64 profile) const;
    void addCalendarSlot(qint64 profile, const QString &slot);
    void selectCalendarSlot(qint64 profile, const QString &slot);
    void removeCalendarSlot(qint64 profile, const QString &slot);
    QVariantList calendarLinks(qint64 profile, bool scheduledOnly = false) const;
    qint64 linkCalendar(qint64 profile, qint64 app, qint64 meeting, const QString &subject, const QVariantMap &event,
                         const QString &round, const QVariantList &contacts, const QVariantMap &firm = {});
    void calendarCheck(qint64 profile, const QString &subject, const QVariantMap &expected, const QVariantMap &event);
    void resolveCalendar(qint64 profile, qint64 app, qint64 meeting, const QString &subject, const QString &action,
                         const QString &revision);
    static bool migrateDebriefs(QSqlDatabase db, QString &error);
    DebriefInput evidence(qint64 profile, qint64 app, qint64 meeting) const;
    RoundBrief roundBrief(qint64 profile, qint64 app, qint64 target) const;
    QVariantMap debrief(qint64 profile, qint64 app, qint64 meeting, const DebriefInput &input) const;
    void saveDebrief(qint64 profile, qint64 app, qint64 meeting, const QVariantMap &draft);
    void reviewDebrief(qint64 profile, qint64 app, qint64 meeting, const QString &action, const QVariantMap &fields);
    QVariantList commitments(qint64 profile) const;
    InterviewVault vault;
    QVariantList applications(qint64 profile) const;
    QVariantList schedule(qint64 profile) const;
    QVariantMap application(qint64 profile, qint64 id) const;
    qint64 track(qint64 profile, qint64 job);
    void select(qint64 profile, qint64 id);
    void update(qint64 profile, qint64 id, const QString &stage, const QString &round, bool archived);

    QVariantList meetings(qint64 profile, qint64 app) const;
    static qint64 scheduledNow(const QVariantList &meetings, qint64 now);
    QVariantList tasks(qint64 profile) const;
    qint64 saveMeeting(qint64 profile, qint64 app, const QVariantMap &meeting);
    void deleteMeeting(qint64 profile, qint64 app, qint64 meeting);
    void changeTask(qint64 profile, qint64 id, const QString &state, qint64 due = 0);
    void changeDraft(qint64 profile, qint64 id, const QString &subject, const QString &body, const QString &to = {});
    void reserveMail(qint64 profile, qint64 app, const QVariantMap &review);
    void finishMail(qint64 profile, qint64 id, const QString &attempt, const QString &gmailId);
    void resolveMail(qint64 profile, qint64 app, qint64 id, bool wasSent);
    void attach(qint64 profile, qint64 app, qint64 meeting, qint64 session);
    struct TranscriptSession {
        qint64 profile = 0, job = 0, session = 0, meeting = 0;
    };
    TranscriptSession startTranscript(qint64 profile, qint64 job, qint64 app, qint64 meeting,
                                      qint64 preparation, bool both, int days);
    void finish(qint64 session);
    void setMeetingState(qint64 profile, qint64 app, qint64 meeting, const QString &state, qint64 ended = 0);
    QVariantList unassigned(qint64 profile, qint64 job) const;
    void linkExisting(qint64 profile, qint64 app, qint64 meeting, qint64 session);
    QHash<qint64, QVariantMap> questionSources(qint64 app) const;
    QStringList previousSuggestions(qint64 profile, qint64 app, const QString &round) const;
    QVariantList suggestions(qint64 profile, qint64 app, const QString &round) const;
    void suggest(qint64 profile, qint64 app, const QString &round, const QVariantList &items, const QString &revision);
    void review(qint64 profile, qint64 app, qint64 prep, const QVariantList &items, bool dismiss);
    void addPracticeQuestion(qint64 profile, qint64 app, qint64 prep, const QString &question);
    static QString normalized(QString question);
    static bool matches(const QuestionRecord &q, const QString &text);

  private:
    qint64 attachSession(qint64 profile, qint64 app, qint64 meeting, qint64 session);
    qint64 insertOpportunityQuestion(qint64 prep, const QString &text, QVector<QuestionRecord> &existing,
                                     bool reuseTrack);
    qint64 trackJob(qint64 profile, qint64 job);
    qint64 calendarApplication(qint64 profile, const QVariantMap &firm, const QString &round);
    QVariantList plannerItems(qint64 profile) const;
    QVariantMap postDraft(qint64 profile, qint64 key, const QString &subject, bool reserve);
    QVariantMap calendarLink(qint64 profile, qint64 meeting, const QByteArray &payload) const;
    QByteArray sealCalendar(qint64 profile, qint64 meeting, const QVariantMap &data) const;
    QVariantMap reviewData(qint64 meeting, bool draft) const;
    void writeReview(qint64 meeting, bool draft, const QVariantMap &data);
    Database &db_;
    QSqlQuery query(const QString &sql, const QVariantList &args = {}) const;
    QVariantMap one(const QString &sql, const QVariantList &args) const;
    QVariantList rows(const QString &sql, const QVariantList &args) const;
    void transaction(const std::function<void()> &action);
    void schedule(qint64 meeting, qint64 ended);
    void transition(qint64 id, const QString &state, qint64 ended);
    void savePrivate(qint64 meeting, const QVariantMap &content);
    QVariantMap privateData(qint64 meeting) const;
};
} // namespace ic
