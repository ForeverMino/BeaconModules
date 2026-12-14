#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include "databasemanager.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    Beacon::DatabaseManager::initialize();

    int exitCode = 0;
    {
        QQmlApplicationEngine engine;
        QObject::connect(
            &engine,
            &QQmlApplicationEngine::objectCreationFailed,
            &app,
            []() { QCoreApplication::exit(-1); },
            Qt::QueuedConnection);
        engine.loadFromModule("BeaconModules", "Main");

        exitCode = QGuiApplication::exec();
    }

    Beacon::DatabaseManager::close();
    return exitCode;
}
