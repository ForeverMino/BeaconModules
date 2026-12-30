#include <QDebug>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QQmlApplicationEngine>
#include "databasemanager.h"

int main(int argc, char* argv[])
{
    QLoggingCategory::setFilterRules(QStringLiteral("qt.multimedia.ffmpeg=false\nqt.multimedia.ffmpeg.*=false"));
    QGuiApplication app(argc, argv);

    if (!Beacon::DatabaseManager::initialize())
    {
        qWarning() << "Failed to initialize BeaconModules SQLite database";
    }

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
