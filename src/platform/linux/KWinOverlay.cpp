#include "platform/common/PlatformInfo.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingReply>
#include <QDBusVirtualObject>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QTemporaryFile>
#include <QTimer>
#include <QUuid>
#include <QWindow>
#include <utility>

namespace ic {
namespace {

const QString kService = QStringLiteral("org.kde.KWin");
const QString kScriptingPath = QStringLiteral("/Scripting");
const QString kScriptingInterface = QStringLiteral("org.kde.kwin.Scripting");
const QString kResultInterface = QStringLiteral("local.superday.Overlay");
constexpr int kTimeoutMs = 2500;

QString quoted(const QString &value)
{
    const QByteArray json = QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(json.mid(1, json.size() - 2));
}

class OverlayRequest final : public QDBusVirtualObject {
public:
    using Result = std::function<void(const QString &, const QString &)>;

    OverlayRequest(QWindow *window, QWindow *second, Result done)
        : QDBusVirtualObject(QCoreApplication::instance()), window_(window), second_(second),
          paired_(second != nullptr), done_(std::move(done))
    {
    }

    void start(const QString &operation)
    {
        if (!bus_.isConnected()) {
            finish({}, QStringLiteral("Could not reach the Plasma session bus."));
            return;
        }
        const QByteArray source = QStringLiteral(R"JS(
            function report(state) {
                callDBus(%1, %2, "local.superday.Overlay", "Report", state);
            }
            function findOverlay(title) {
                var matches = workspace.windowList().filter(function (w) {
                    if (!w || w.deleted || w.pid !== %3 || !title)
                        return false;
                    // KWin appends the application name, so the caption is
                    // "Superday Notes Overlay — Superday" while Qt's title is not.
                    if (w.caption === title || w.captionNormal === title)
                        return true;
                    return !!w.caption && w.caption.indexOf(title) === 0
                        && w.caption.charAt(title.length) === " ";
                });
                return matches.length === 1 ? matches[0] : null;
            }
            %4
        )JS").arg(quoted(bus_.baseService()), quoted(resultPath_),
                  QString::number(QCoreApplication::applicationPid()), operation).toUtf8();
        if (!script_.open() || script_.write(source) != source.size() || !script_.flush()) {
            finish({}, QStringLiteral("Could not prepare the KWin window request."));
            return;
        }
        script_.close();
        if (!bus_.registerVirtualObject(resultPath_, this)) {
            finish({}, QStringLiteral("Could not register the KWin reply handler."));
            return;
        }
        registered_ = true;
        auto load = QDBusMessage::createMethodCall(kService, kScriptingPath, kScriptingInterface, QStringLiteral("loadScript"));
        load.setAutoStartService(false);
        load << script_.fileName() << name_;
        auto *watcher = new QDBusPendingCallWatcher(bus_.asyncCall(load, kTimeoutMs), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
            const QDBusPendingReply<int> loaded = *watcher;
            watcher->deleteLater();
            if (loaded.isError() || loaded.value() < 0) {
                finish({}, QStringLiteral("KWin could not load the overlay request."));
                return;
            }
            owner_ = loaded.reply().service();
            // The loadScript reply on this session has an empty service name, so a
            // follow-up call to that name never reaches KWin. Use the bus owner.
            if (owner_.isEmpty() && bus_.interface())
                owner_ = bus_.interface()->serviceOwner(kService);
            if (owner_.isEmpty())
                owner_ = kService;
            if (!window_ || !window_->isVisible() || (paired_ && (!second_ || !second_->isVisible()))) {
                finish({}, {});
                return;
            }
            auto run = QDBusMessage::createMethodCall(owner_, QStringLiteral("/Scripting/Script%1").arg(loaded.value()),
                                                      QStringLiteral("org.kde.kwin.Script"), QStringLiteral("run"));
            auto *runner = new QDBusPendingCallWatcher(bus_.asyncCall(run, kTimeoutMs), this);
            connect(runner, &QDBusPendingCallWatcher::finished, this, [this, runner] {
                const QDBusPendingReply<> reply = *runner;
                runner->deleteLater();
                if (reply.isError())
                    finish({}, QStringLiteral("KWin could not run the overlay request."));
            });
            QTimer::singleShot(kTimeoutMs, this, [this] {
                finish({}, QStringLiteral("KWin did not confirm the overlay request."));
            });
        });
    }

    QString introspect(const QString &) const override
    {
        return QStringLiteral(R"(<interface name="local.superday.Overlay">
            <method name="Report"><arg type="s" direction="in"/></method></interface>)");
    }

    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override
    {
        if (owner_.isEmpty() || message.service() != owner_ || message.interface() != kResultInterface
            || message.member() != QStringLiteral("Report") || message.arguments().size() != 1)
            return false;

        connection.send(message.createReply());
        finish(message.arguments().first().toString(), {});
        return true;
    }

private:
    void finish(const QString &state, const QString &error)
    {
        if (!done_)
            return;
        if (registered_) {
            bus_.unregisterObject(resultPath_);
            auto unload = QDBusMessage::createMethodCall(owner_.isEmpty() ? kService : owner_, kScriptingPath,
                                                        kScriptingInterface, QStringLiteral("unloadScript"));
            unload.setAutoStartService(false);
            unload << name_;
            bus_.asyncCall(unload, kTimeoutMs);
        }
        auto done = std::exchange(done_, {});
        done(state, error);
        deleteLater();
    }

    const QPointer<QWindow> window_;
    const QPointer<QWindow> second_;
    const bool paired_;
    Result done_;
    QDBusConnection bus_ = QDBusConnection::sessionBus();
    QTemporaryFile script_{QDir::tempPath() + QStringLiteral("/superday-overlay-XXXXXX.js")};
    const QString id_ = QUuid::createUuid().toString(QUuid::Id128);
    const QString resultPath_ = QStringLiteral("/Superday/Overlay/request") + id_;
    const QString name_ = QStringLiteral("superday-overlay-") + id_;
    QString owner_;
    bool registered_ = false;
};

}  // namespace

void requestKWinKeepAbove(QWindow *window, bool enabled, KeepAboveResult done)
{
    auto *request = new OverlayRequest(window, nullptr, [enabled, done = std::move(done)](const QString &state, const QString &error) {
        if (state == QStringLiteral("on") || state == QStringLiteral("off")) {
            const bool applied = state == QStringLiteral("on");
            done(applied, applied == enabled ? QString() : QStringLiteral("KWin kept the existing stacking state."));
        } else {
            done(std::nullopt, error.isEmpty() ? QStringLiteral("KWin could not identify the Superday overlay.") : error);
        }
    });
    request->start(QStringLiteral(R"JS(
        var target = findOverlay(%1);
        if (target) target.keepAbove = %2;
        report(!target ? "missing" : target.keepAbove ? "on" : "off");
    )JS").arg(quoted(window->title()), enabled ? QStringLiteral("true") : QStringLiteral("false")));
}

void requestKWinPlacement(QWindow *question, QWindow *notes, const QString &screenName, PlacementResult done)
{
    auto *request = new OverlayRequest(question, notes, [done = std::move(done)](const QString &state, const QString &error) {
        if (state == QStringLiteral("placed"))
            done({});
        else if (!error.isEmpty())
            done(error);
        else
            done(state.isEmpty() ? QStringLiteral("KWin could not arrange both overlays.") : state);
    });
    // A toplevel may still be waiting for its first frame. Stop observing as soon
    // as the pair exists. The request timeout also unloads the temporary script.
    request->start(QStringLiteral(R"JS(
        function placePair() {
            try {
                var question = findOverlay(%1);
                var notes = findOverlay(%2);
                if (!question || !notes)
                    return;
                try { workspace.windowAdded.disconnect(placePair); } catch (ignore) {}
                var screen = workspace.screens.find(function (s) { return s.name === %3; });
                var area = screen
                    ? workspace.clientArea(KWin.MaximizeArea, screen, workspace.currentDesktop)
                    : workspace.clientArea(KWin.MaximizeArea, question);
                var top = Math.floor(area.height / 2);
                function place(win, offset, height) {
                    win.frameGeometry = {
                        x: area.x,
                        y: area.y + offset,
                        width: Math.min(%4, area.width),
                        height: height
                    };
                }
                place(question, 0, top);
                place(notes, top, area.height - top);
                report("placed");
            } catch (failure) {
                report("error:" + failure);
            }
        }
        workspace.windowAdded.connect(placePair);
        placePair();
    )JS").arg(quoted(question->title()), quoted(notes->title()), quoted(screenName), QString::number(question->width())));
}

}  // namespace ic
