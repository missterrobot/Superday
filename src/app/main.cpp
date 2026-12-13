#include "app/Backend.h"
#include "platform/common/PlatformInfo.h"

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>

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
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    ic::Backend backend;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] {
        QCoreApplication::exit(1);
    }, Qt::QueuedConnection);
    engine.loadFromModule(QStringLiteral("Superday"), QStringLiteral("Main"));
    if (engine.rootObjects().isEmpty())
        return 1;
    return app.exec();
}
