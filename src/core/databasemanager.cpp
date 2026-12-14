#include "databasemanager.h"
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>

namespace Beacon
{
    bool DatabaseManager::initialize()
    {
        if (QSqlDatabase::contains(kConnectionName))
        {
            QSqlDatabase existing = QSqlDatabase::database(kConnectionName);
            if (existing.isOpen())
            {
                return true;
            }
        }

        const QString dirPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (dirPath.isEmpty() || !QDir().mkpath(dirPath))
        {
            return false;
        }

        const QString dbPath = dirPath + QStringLiteral("/beacon_modules.db");
        const QString legacyNotesDb = dirPath + QStringLiteral("/notes.db");
        if (!QFile::exists(dbPath) && QFile::exists(legacyNotesDb))
        {
            QFile::copy(legacyNotesDb, dbPath);
        }

        QSqlDatabase db = QSqlDatabase::contains(kConnectionName)
                              ? QSqlDatabase::database(kConnectionName)
                              : QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), kConnectionName);

        db.setDatabaseName(dbPath);
        if (!db.open())
        {
            qWarning() << "DatabaseManager:" << db.lastError().text();
            return false;
        }

        QSqlQuery query(db);
        query.exec(QStringLiteral("PRAGMA foreign_keys = ON;"));
        query.exec(QStringLiteral("PRAGMA journal_mode = WAL;"));
        query.exec(QStringLiteral("PRAGMA synchronous = NORMAL;"));
        query.exec(QStringLiteral("PRAGMA busy_timeout = 5000;"));

        return true;
    }

    QSqlDatabase DatabaseManager::database()
    {
        if (!QSqlDatabase::contains(kConnectionName))
        {
            initialize();
        }
        return QSqlDatabase::database(kConnectionName);
    }

    void DatabaseManager::close()
    {
        if (QSqlDatabase::contains(kConnectionName))
        {
            {
                QSqlDatabase db = QSqlDatabase::database(kConnectionName);
                if (db.isOpen())
                {
                    db.close();
                }
            }
            QSqlDatabase::removeDatabase(kConnectionName);
        }
    }
}

