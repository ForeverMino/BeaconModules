#include "databasemanager.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>

namespace Beacon
{
    QString DatabaseManager::connectionName()
    {
        return QStringLiteral("BeaconModulesConnection");
    }

    bool DatabaseManager::initialize()
    {
        const QString connName = connectionName();
        if (QSqlDatabase::contains(connName))
        {
            const QSqlDatabase existing = QSqlDatabase::database(connName, false);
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

        // Migrate legacy notes.db on first launch so existing notes are preserved
        const QString dbPath = dirPath + QStringLiteral("/beacon_modules.db");
        if (const QString legacyNotesDb = dirPath + QStringLiteral("/notes.db");
            !QFile::exists(dbPath) && QFile::exists(legacyNotesDb))
        {
            if (!QFile::copy(legacyNotesDb, dbPath))
            {
                qWarning() << "DatabaseManager: failed copying legacy notes.db";
            }
        }

        QSqlDatabase db = QSqlDatabase::contains(connName)
                              ? QSqlDatabase::database(connName)
                              : QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connName);

        db.setDatabaseName(dbPath);
        if (!db.open())
        {
            qWarning() << "DatabaseManager:" << db.lastError().text();
            db = QSqlDatabase();
            QSqlDatabase::removeDatabase(connName);
            return false;
        }

        // Set busy_timeout first so WAL mode setup waits cleanly on transient locks
        QSqlQuery query(db);
        query.exec(QStringLiteral("PRAGMA busy_timeout = 5000;"));
        query.exec(QStringLiteral("PRAGMA foreign_keys = ON;"));
        query.exec(QStringLiteral("PRAGMA journal_mode = WAL;"));
        query.exec(QStringLiteral("PRAGMA synchronous = NORMAL;"));

        return true;
    }

    QSqlDatabase DatabaseManager::database()
    {
        const QString connName = connectionName();
        if (!QSqlDatabase::contains(connName) || !QSqlDatabase::database(connName, false).isOpen())
        {
            initialize();
        }
        return QSqlDatabase::database(connName);
    }

    void DatabaseManager::close()
    {
        const QString connName = connectionName();
        if (QSqlDatabase::contains(connName))
        {
            {
                QSqlDatabase db = QSqlDatabase::database(connName);
                if (db.isOpen())
                {
                    db.close();
                }
            }
            QSqlDatabase::removeDatabase(connName);
        }
    }
} // namespace Beacon
