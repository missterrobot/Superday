#include "app/Backend.h"
#include "platform/common/PlatformInfo.h"

#include <QDir>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    // Resolve the existing data directory before updating the public app identity.
    QGuiApplication::setApplicationName(QStringLiteral("Interview Copilot"));
    QGuiApplication::setOrganizationName(QStringLiteral("InterviewCopilot"));
    ic::appDataDirectory();
    QGuiApplication::setApplicationName(QStringLiteral("Superday"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Superday"));
    QGuiApplication::setOrganizationName(QStringLiteral("Superday"));
    QGuiApplication::setOrganizationDomain(QStringLiteral("superday.local"));
    QGuiApplication::setDesktopFileName(QStringLiteral("superday"));
    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/superday.png")));
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    // Recreate the backend and every QML page when the account changes.
    // No pending editor, model reply or preview may cross workspace boundaries.
    constexpr int reopen = 72;
    int code = 0;
    QString resumePage;
    int resumeSetting = 6;
    do {
        ic::Backend backend;
        QQmlApplicationEngine engine;
#if defined(Q_OS_WIN)
        const QString bundledQml = QCoreApplication::applicationDirPath() + QStringLiteral("/qml");
        if (QDir(bundledQml).exists())
            engine.addImportPath(bundledQml);
#endif
        engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
        QObject::connect(backend.account(), &ic::AccountController::reopen, &engine, [&] {
            resumePage.clear();
            resumeSetting = 6;
            if ((backend.account()->applyingSync() || backend.account()->reconnecting()) && !engine.rootObjects().isEmpty()) {
                resumePage = backend.page();
                resumeSetting = engine.rootObjects().first()->property("settingsIndex").toInt();
            }
            QCoreApplication::exit(reopen);
        });
        engine.loadFromModule(QStringLiteral("Superday"), QStringLiteral("Main"));
        if (engine.rootObjects().isEmpty())
            return 1;
#if defined(Q_OS_WIN)
        ic::configureMainWindowGraphics(qobject_cast<QQuickWindow *>(engine.rootObjects().first()));
#endif
        if (code == reopen) {
            if (resumePage.isEmpty() || resumePage == "settings" || resumePage == "diagnostics")
                QMetaObject::invokeMethod(engine.rootObjects().first(), "switchSetting", Q_ARG(QVariant, resumeSetting));
            else
                backend.setPage(resumePage);
        }
        code = app.exec();
    } while (code == reopen);
    return code;
}
