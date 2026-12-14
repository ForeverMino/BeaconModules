#include "databasemanager.h"
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QDir>
#include <QSqlError>
#include <QDebug>
#include <QDateTime>

namespace Beacon
{
    DatabaseManager::DatabaseManager() {}

    DatabaseManager::~DatabaseManager()
    {
        if(QSqlDatabase::contains(kConnectionName))
        {
            QSqlDatabase db = QSqlDatabase::database(kConnectionName);
            db.close();
        }

        QSqlDatabase::removeDatabase(kConnectionName);
    }

    bool DatabaseManager::initialize()
    {
        const QString dirPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

        if(dirPath.isEmpty() || !QDir().mkpath(dirPath)) return false;

        QSqlDatabase db = QSqlDatabase::contains(kConnectionName) ? QSqlDatabase::database(kConnectionName)
                                                                   : QSqlDatabase::addDatabase("QSQLITE", kConnectionName);

        db.setDatabaseName(dirPath + "/notes.db");
        if(!db.open()) return false;

        QSqlQuery query(db);

        query.exec("PRAGMA foreign_keys = ON;");
        query.exec("PRAGMA journal_mode = WAL;");

        return true;
    }
}

