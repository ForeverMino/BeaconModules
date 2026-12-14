#ifndef DATABASEMANAGER_H
#define DATABASEMANAGER_H

#include <QString>
#include <QSqlDatabase>


namespace Beacon
{
    class DatabaseManager
    {
    public:

        DatabaseManager();
        ~DatabaseManager();

        bool initialize();
        static QSqlDatabase database() { return QSqlDatabase::database(kConnectionName); }



    private:
        static inline const QString kConnectionName = QStringLiteral("BeaconModulesConnection");
    };
}


#endif // DATABASEMANAGER_H
