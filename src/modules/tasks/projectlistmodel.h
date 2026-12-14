#ifndef PROJECTLISTMODEL_H
#define PROJECTLISTMODEL_H

#include <QAbstractListModel>
#include <QQmlEngine>
#include <QByteArray>
#include <QHash>
#include <QModelIndex>
#include <QString>
#include <QVariant>
#include <optional>
#include <vector>
#include "tasktypes.h"

namespace Beacon::Tasks
{
    class ProjectListModel : public QAbstractListModel
    {
        Q_OBJECT
        QML_ANONYMOUS

    public:

        explicit ProjectListModel(QObject* parent = nullptr);

        enum ProjectRoles
        {
            projectIdRole = Qt::UserRole + 1,
            nameRole,
            colorHexRole,
            sortOrderRole,
            totalTaskCountRole,
            completedTaskCountRole
        };

        QHash<int, QByteArray> roleNames() const override;
        int rowCount(const QModelIndex& parent = QModelIndex()) const override;
        QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

        void setProjects(std::vector<Project> projects);
        bool addProject(const Project& project);
        bool updateProject(int projectId, const QString& name, const QString& colorHex);
        bool removeProject(int projectId);
        void updateTaskCounts(int projectId, int totalCount, int completedCount);
        std::optional<Project> getProjectById(int projectId) const;
        const std::vector<Project>& projects() const { return m_projects; }

    private:
        std::vector<Project> m_projects;

    };
}

#endif // PROJECTLISTMODEL_H
