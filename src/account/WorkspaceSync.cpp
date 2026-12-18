#include "account/WorkspaceSync.h"
#include "account/WorkspaceBackup.h"
#include "persistence/Database.h"
#include "security/InterviewVault.h"
#include <QDateTime>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSqlQuery>
#include <QUuid>
#include <QFutureWatcher>
#include <QtConcurrent>

namespace ic {
namespace {
QString encode(const QJsonObject &v)
{
    return QString::fromUtf8(QJsonDocument(v).toJson(QJsonDocument::Compact));
}
bool includes(const QJsonObject &a, const QJsonObject &b)
{
    for (auto i = b.begin(); i != b.end(); ++i)
        if (a[i.key()].toInteger() < i.value().toInteger())
            return false;
    return true;
}
void merge(QJsonObject &a, const QJsonObject &b)
{
    for (auto i = b.begin(); i != b.end(); ++i)
        if (a[i.key()].toInteger() < i.value().toInteger())
            a[i.key()] = i.value();
}
bool valid(const QJsonObject &clock, const QString &owner)
{
    if (!clock.contains(owner) || clock.size() > 100)
        return false;
    for (auto i = clock.begin(); i != clock.end(); ++i)
        if (QUuid(i.key()).isNull() || i.value().toInteger() < 1 || i.value().toInteger() > 1000000000)
            return false;
    return true;
}
}
WorkspaceSync::WorkspaceSync(QNetworkAccessManager *network) : drive_(network)
{
    connect(&drive_, &DriveBackup::syncListed, this, &WorkspaceSync::listed);
    connect(&drive_, &DriveBackup::downloaded, this, &WorkspaceSync::download);
    connect(&drive_, &DriveBackup::syncUploaded, this, [this](const QString &id, const QString &version) {
        if (!version.isEmpty()) {
            auto &r = known_[id];
            r.file = id;
            r.version = version;
            r.clock = pending_.value("clock").toObject();
            r.device = pending_.value("origin").toString();
            r.hash = pendingHash_;
        }
        commit(pending_, pendingHash_);
    });
    connect(&drive_, &DriveBackup::failed, this, [this](const QString &msg) { complete(msg, true); });
}
void WorkspaceSync::configure(Database &db, InterviewVault &vault, const QString &root, const QString &subject,
                              const QString &guestRoot)
{
    cancel();
    db_ = &db;
    vault_ = &vault;
    root_ = root;
    guestRoot_ = guestRoot;
    subject_ = subject;
    lastChange_ = -1;
}
void WorkspaceSync::cancel()
{
    ++generation_;
    drive_.cancel();
    needsLegacyKey_ = false;
    token_.clear();
    phrase_.clear();
    known_.clear();
    latestData_.clear();
    latestId_.clear();
    queue_.clear();
    conflicts_.clear();
    conflictSet_.clear();
    safe_ = {};
}
void WorkspaceSync::complete(const QString &message, bool problem)
{
    latestData_.clear();
    latestId_.clear();
    token_.clear();
    phrase_.clear();
    safe_ = {};
    emit finished(message, problem);
}
qint64 WorkspaceSync::changeCount() const
{
    if (!db_) return -1;
    QSqlQuery q(db_->sql());
    return q.exec("SELECT total_changes()") && q.next() ? q.value(0).toLongLong() : -1;
}
bool WorkspaceSync::changedLocally() const { return lastChange_ < 0 || changeCount() != lastChange_; }

void WorkspaceSync::start(const QString &token, const QString &phrase, const std::function<bool()> &safe,
                          const QString &choice, bool accountKey)
{
    needsLegacyKey_ = false;
    if (accountKey != accountKey_) cancel();
    ++generation_;
    accountKey_ = accountKey;
    if (!db_ || token.isEmpty() || subject_.isEmpty() || phrase.size() < 12 || !safe || !safe()) {
        complete("Sync paused. Finish the current task first.", true);
        return;
    }
    auto state = db_->preference("sync.state");
    state_ = QJsonDocument::fromJson(state.toUtf8()).object();
    if (!state.isEmpty() && !valid(state_["clock"].toObject(), state_["origin"].toString())) {
        complete("Sync history is unavailable. Local data is safe.", true);
        return;
    }
    token_ = token;
    phrase_ = phrase;
    safe_ = safe;
    choice_ = choice;
    loadId_.clear();
    queue_.clear();
    drive_.listSync(token);
}
bool WorkspaceSync::reserve(qint64 size)
{
    // Count attempted transfers too, so an offline retry loop cannot run up usage.
    const auto day = QDate::currentDate().toString(Qt::ISODate);
    const auto usage = db_->preference("sync.traffic").split('/');
    const qint64 bytes = usage.value(0) == day ? usage.value(1).toLongLong() : 0;
    if (size <= 0 || size > maxTransfer || bytes < 0 || bytes > 64 * 1024 * 1024 - size ||
        !db_->setPreference("sync.traffic", day + "/" + QString::number(bytes + size))) {
        complete("Sync paused. Limit is 8 MiB per file and 64 MiB per day on this device.", true);
        return false;
    }
    return true;
}
void WorkspaceSync::listed(const QVariantList &rows)
{
    QJsonObject versions;
    for (const auto &v : rows) {
        const auto f = v.toMap();
        const auto id = f["id"].toString(), version = f["version"].toString();
        if (versions.contains(id) || f["size"].toLongLong() > maxTransfer) {
            complete("Unexpected or oversized sync file. Local data is unchanged.", true);
            return;
        }
        versions[id] = version;
        if (known_.value(id).version != version)
            queue_.append(f);
        else {
            // A freshly uploaded revision has no size or timestamp until its
            // first listing. It may be picked during conflict resolution.
            auto &r = known_[id];
            r.bytes = f["size"].toLongLong();
            r.label = QDateTime::fromString(f["modifiedTime"].toString(), Qt::ISODate)
                          .toLocalTime().toString("MMM d, yyyy h:mm:ss AP");
        }
    }
    for (auto i = known_.begin(); i != known_.end();) {
        if (!versions.contains(i.key()))
            i = known_.erase(i);
        else
            ++i;
    }
    previousSet_ = encode(versions).toUtf8();
    if (!choice_.isEmpty() && previousSet_ != conflictSet_) {
        choice_.clear();
        conflicts_.clear();
    }
    if (rows.isEmpty() && !state_.isEmpty()) {
        complete("No remote copies found. Sync paused to protect your data.", true);
        return;
    }
    next();
}
void WorkspaceSync::next()
{
    if (queue_.isEmpty()) {
        decide();
        return;
    }
    downloading_ = queue_.takeFirst().toMap();
    if (reserve(downloading_["size"].toLongLong()))
        drive_.download(token_, downloading_["id"].toString(), int(downloading_["size"].toLongLong()));
}
void WorkspaceSync::download(const QByteArray &bytes)
{
    if (!safe_ || !safe_()) {
        complete("Sync paused during a session or edit.");
        return;
    }
    if (bytes.size() > maxTransfer) {
        complete("The sync file exceeds the 8 MiB limit.", true);
        return;
    }
    if (accountKey_ && bytes.startsWith("SUPERDAY1")) {
        needsLegacyKey_ = true;
        complete("This workspace uses your original sync passphrase.", true);
        return;
    }
    auto *watcher = new QFutureWatcher<QCborMap>(this);
    connect(watcher, &QFutureWatcher<QCborMap>::finished, this,
            [this, watcher, generation = generation_, size = bytes.size(), legacy = bytes.startsWith("SUPERDAY1")] {
        watcher->deleteLater();
        if (generation == generation_) decoded(watcher->result(), size, legacy);
    });
    watcher->setFuture(QtConcurrent::run([bytes, subject = subject_, key = phrase_, managed = accountKey_] {
        QString error;
        return WorkspaceBackup::openSync(bytes, subject, key, error, managed);
    }));
}
void WorkspaceSync::decoded(const QCborMap &data, qint64 size, bool legacy)
{
    if (!safe_ || !safe_()) {
        complete("Sync paused during a session or edit.");
        return;
    }
    const auto meta = data.value(QStringLiteral("sync")).toMap().toJsonObject();
    Revision item;
    item.bytes = size;
    item.file = downloading_["id"].toString();
    item.version = downloading_["version"].toString();
    item.label = QDateTime::fromString(downloading_["modifiedTime"].toString(), Qt::ISODate)
                     .toLocalTime().toString("MMM d, yyyy h:mm:ss AP");
    item.clock = meta["clock"].toObject();
    item.device = meta["origin"].toString();
    item.hash = meta["hash"].toString().toLatin1();
    if (data.isEmpty() || item.hash.size()!=64 || !valid(item.clock, item.device)) {
        needsLegacyKey_ = !accountKey_ && legacy;
        complete(accountKey_
                     ? "Cannot verify the synced workspace. Your local data is safe."
                     : "Cannot unlock the synced workspace. Check your sync passphrase.", true);
        return;
    }
    if (loadId_.isEmpty()) {
        known_[item.file] = item;
        latestId_ = item.file;
        latestData_ = data;
        next();
        return;
    }
    // Re-read only the winning revision before switching. Recheck both ends
    // after the network request so a late edit cannot be discarded.
    if (known_.value(loadId_).clock != item.clock || known_.value(loadId_).hash != item.hash) {
        known_.clear();
        complete("Changes arrived during sync. Will recheck.");
        return;
    }
    apply(data);
}
void WorkspaceSync::apply(const QCborMap &data)
{
    QString error;
    bool empty = false;
    if (WorkspaceBackup::fingerprint(*db_, empty, error) != pendingHash_ || !safe_()) {
        complete("Changes arrived during sync. Will recheck.");
        return;
    }
    if (!WorkspaceBackup::applySync(data, *db_, root_, phrase_, encode(pending_), error)) {
        complete(error.isEmpty() ? "Unable to apply synced changes." : error, true);
        return;
    }
    token_.clear();
    phrase_.clear();
    emit applied();
}
bool WorkspaceSync::importLocal()
{
    // Called only after a complete, successful Drive listing and a check
    // that the signed-in workspace is empty. Never merge two workspaces.
    const auto path = guestRoot_ + "/interview-copilot.sqlite";
    if (guestRoot_.isEmpty() || !QFileInfo::exists(path)) return false;
    Database guest(path);
    QString error;
    bool empty = false;
    if (!guest.isOpen() || WorkspaceBackup::fingerprint(guest, empty, error).isEmpty()) {
        complete("Cannot read the local workspace. Will retry.", true);
        return true;
    }
    if (empty) return false;
    const auto account = QFileInfo(root_).fileName();
    const auto owner = guest.preference("local.importOwner");
    if (!owner.isEmpty() && owner != account) return false;
    if (account.isEmpty() || !guest.setPreference("local.importOwner", account) ||
        !WorkspaceBackup::copyLocal(guest, root_, error)) {
        complete(error.isEmpty() ? "Cannot copy local work. Will retry." : error, true);
        return true;
    }
    token_.clear();
    phrase_.clear();
    emit applied();
    return true;
}
void WorkspaceSync::decide()
{
    if (!safe_ || !safe_()) {
        complete("Sync paused during a session or edit.");
        return;
    }
    QString error;
    bool empty = false;
    const auto hash = WorkspaceBackup::fingerprint(*db_, empty, error);
    if (hash.isEmpty()) { complete(error, true); return; }
    if (accountKey_ && state_.isEmpty() && db_->preference("sync.firstCheck").isEmpty()) {
        if (known_.isEmpty() && empty && importLocal()) return;
        if (!db_->setPreference("sync.firstCheck", "done")) {
            complete("Cannot save sync settings.", true);
            return;
        }
    }
    auto device = db_->preference("sync.device");
    if (QUuid(device).isNull()) {
        device = QUuid::createUuid().toString(QUuid::WithoutBraces);
        if (!db_->setPreference("sync.device", device)) {
            complete("Cannot save this device's sync identity.", true); return;
        }
    }
    // QJsonObject::operator[] on a mutable object inserts an absent key.
    // A fresh installation must stay distinguishable from an edited replica.
    const auto base = state_.value("clock").toObject();
    const bool dirty = state_.isEmpty() ? !empty : state_.value("hash").toString().toLatin1() != hash;
    QJsonObject combined = base;
    QString own;
    QList<Revision> heads;
    for (const auto &r : std::as_const(known_)) {
        if (r.device == device) {
            if (!own.isEmpty()) {
                complete("Duplicate sync identity detected. Local changes are safe.", true); return;
            }
            own = r.file;
        }
        merge(combined, r.clock);
        bool newer = false;
        for (const auto &other : std::as_const(known_))
            if (r.clock != other.clock && includes(other.clock, r.clock)) { newer = true; break; }
        if (!newer) heads.append(r);
    }
    const bool changed = !includes(base, combined);
    conflicts_.clear();
    if (!changed) {
        if (dirty || state_.value("publish").toBool())
            publish(combined, hash, device, own);
        else {
            lastChange_ = changeCount();
            complete("Up to date");
        }
        return;
    }
    if (heads.size() == 1 && heads.first().hash == hash && includes(heads.first().clock, base)) {
        const auto &r = heads.first();
        commit({{"origin",r.device},{"clock",r.clock}}, hash);
        return;
    }
    if (conflictLocal_ != hash) choice_.clear();
    const bool conflict = dirty || heads.size() != 1 || !includes(heads.first().clock, base);
    if (conflict && choice_ == "here") {
        publish(combined, hash, device, own);
        return;
    }
    for (const auto &r : heads) {
        if (!conflict || choice_ == r.file) {
            pending_ = {{"clock",combined}, {"origin",r.device}, {"hash",QString::fromLatin1(r.hash)},
                        {"publish", combined != r.clock}};
            pendingHash_ = hash;
            loadId_ = r.file;
            if (latestId_ == r.file) {
                apply(latestData_);
                return;
            }
            downloading_ = {{"id",r.file},{"version",r.version},{"modifiedTime",r.label}};
            if (reserve(qMax<qint64>(1, r.bytes)))
                drive_.download(token_, r.file, int(r.bytes));
            return;
        }
        conflicts_.append(QVariantMap{{"id",r.file},{"label",r.label + " · " + r.device.left(6)}});
    }
    conflictSet_ = previousSet_;
    conflictLocal_ = hash;
    complete("Both devices have changes. Choose which workspace to sync.", true);
}
void WorkspaceSync::publish(QJsonObject clock, const QByteArray &hash, const QString &device, const QString &file)
{
    clock[device] = clock[device].toInteger() + 1;
    pending_ = {{"origin",device},{"clock",clock},{"hash",QString::fromLatin1(hash)}};
    pendingHash_ = hash;
    QString error;
    auto task = WorkspaceBackup::prepareEncryption(*db_, *vault_, subject_, phrase_,
                                                  QCborMap::fromJsonObject(pending_), error, accountKey_);
    if (!task) { complete(error, true); return; }
    using Result = QPair<QByteArray, QString>;
    auto *watcher = new QFutureWatcher<Result>(this);
    connect(watcher, &QFutureWatcher<Result>::finished, this, [this, watcher, file, generation = generation_] {
        watcher->deleteLater();
        if (generation != generation_) return;
        if (!safe_ || !safe_()) {
            complete("Sync paused during a session or edit.");
            return;
        }
        const auto [payload, error] = watcher->result();
        if (payload.isEmpty()) { complete(error, true); return; }
        if (reserve(payload.size())) drive_.uploadSync(token_, payload, file);
    });
    watcher->setFuture(QtConcurrent::run([task = std::move(task)] {
        Result result;
        result.first = task(result.second);
        return result;
    }));
}
void WorkspaceSync::commit(const QJsonObject &state, const QByteArray &hash)
{
    auto v = state;
    v["hash"] = QString::fromLatin1(hash);
    if (!db_->setPreference("sync.state",encode(v))) {
        complete("Could not save sync progress. Will recheck.", true); return;
    }
    lastChange_ = changeCount();
    bool empty = false;
    QString error;
    if (WorkspaceBackup::fingerprint(*db_, empty, error) != hash) {
        lastChange_ = -1;
        complete("More local changes pending.");
        return;
    }
    complete("Up to date");
}
} // namespace ic
