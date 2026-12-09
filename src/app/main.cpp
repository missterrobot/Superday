#include "app/Backend.h"

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("Interview Copilot"));
    QGuiApplication::setOrganizationName(QStringLiteral("InterviewCopilot"));
    QGuiApplication::setOrganizationDomain(QStringLiteral("interviewcopilot.local"));
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    ic::Backend backend;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] {
        QCoreApplication::exit(1);
    }, Qt::QueuedConnection);
    engine.loadFromModule(QStringLiteral("InterviewCopilot"), QStringLiteral("Main"));
    if (engine.rootObjects().isEmpty())
        return 1;
    return app.exec();
}
