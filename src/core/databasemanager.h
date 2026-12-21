#ifndef DATABASEMANAGER_H
#define DATABASEMANAGER_H

#include <QSqlDatabase>
#include <QString>

namespace Beacon
{
    // Manages the single shared SQLite connection used across all Beacon modules.
    class DatabaseManager
    {
    public:
        static bool initialize();
        static QSqlDatabase database();
        static void close();

    private:
        static QString connectionName();
    };
} // namespace Beacon

#endif // DATABASEMANAGER_H
