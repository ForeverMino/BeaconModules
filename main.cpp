#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include "databasemanager.h"

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);

    Beacon::DatabaseManager::initialize();

    // Scope engine lifetime so QML singletons flush pending writes before closing SQLite
    const int exitCode = [&] {
        QQmlApplicationEngine engine;
        QObject::connect(
            &engine,
            &QQmlApplicationEngine::objectCreationFailed,
            &app,
            [] { QCoreApplication::exit(-1); },
            Qt::QueuedConnection);
        engine.loadFromModule("BeaconModules", "Main");

        return QGuiApplication::exec();
    }();

    Beacon::DatabaseManager::close();
    return exitCode;
}
