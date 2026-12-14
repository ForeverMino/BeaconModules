#ifndef DATABASEMANAGER_H
#define DATABASEMANAGER_H

#include <QString>
#include <QSqlDatabase>


namespace Beacon
{
    class DatabaseManager
    {
    public:
        static bool initialize();
        static QSqlDatabase database();
        static void close();

    private:
        static inline const QString kConnectionName = QStringLiteral("BeaconModulesConnection");
    };
}


#endif // DATABASEMANAGER_H
