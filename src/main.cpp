#include <QCoreApplication>
#include <QDebug>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <qqml.h>

#include "core/appcore.h"
#include "prompt/promptcontroller.h"
#include "prompt/promptgraphmodel.h"
#include "prompt/promptrepository.h"

#ifndef PROMOUT_URI
#define PROMOUT_URI "Promout"
#endif

#ifndef PROMOUT_BACKEND_URI
#define PROMOUT_BACKEND_URI "Promout.Backend"
#endif

#ifndef PROMOUT_VERSION
#define PROMOUT_VERSION "0.8.7"
#endif

int main(int argc, char *argv[])
{
    // Do not force a Qt Quick Controls style here. Let Qt choose the platform/default
    // style from the user's Qt installation. This avoids startup failures on Qt
    // builds that do not ship an optional style plugin and keeps the app closer to
    // the host desktop conventions.
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("Promout"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("promout.local"));
    QCoreApplication::setApplicationName(QStringLiteral("Promout"));
    QCoreApplication::setApplicationVersion(QStringLiteral(PROMOUT_VERSION));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/promout-256.png")));

    // These objects live longer than the QML engine and remain on the GUI thread.
    AppCore app_core;
    PromptRepository prompt_repository;
    PromptGraphModel prompt_graph_model;
    PromptController prompt_controller(&prompt_repository, &prompt_graph_model);

    QObject::connect(&prompt_controller, &PromptController::userMessage, &app_core, &AppCore::setStatusMessage);
    QObject::connect(&prompt_controller, &PromptController::errorOccurred, &app_core, [&app_core](const QString &message) {
        app_core.setStatusMessage(QStringLiteral("Error: %1").arg(message));
        qWarning().noquote() << message;
    });

    qmlRegisterSingletonInstance(PROMOUT_BACKEND_URI, 1, 0, "AppCore", &app_core);
    qmlRegisterSingletonInstance(PROMOUT_BACKEND_URI, 1, 0, "PromptGraphModel", &prompt_graph_model);
    qmlRegisterSingletonInstance(PROMOUT_BACKEND_URI, 1, 0, "PromptController", &prompt_controller);

    if (!prompt_controller.load()) {
        qWarning() << "Promout started without a loaded prompt database.";
    }

    QQmlApplicationEngine engine;
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(EXIT_FAILURE); },
        Qt::QueuedConnection);

    engine.loadFromModule(PROMOUT_URI, "Main");

    return QGuiApplication::exec();
}
