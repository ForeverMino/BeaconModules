#ifndef PROJECTLISTMODEL_H
#define PROJECTLISTMODEL_H

#include <QAbstractListModel>
#include <QByteArray>
#include <QHash>
#include <QQmlEngine>
#include <QString>
#include <QVariant>
#include <cstdint>
#include <optional>
#include <vector>
#include "tasktypes.h"

namespace Beacon::Tasks
{

// Exposes task projects and their live completion counts to QML.
class ProjectListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ANONYMOUS

public:
    explicit ProjectListModel(QObject* parent = nullptr);

    enum ProjectRoles : std::uint16_t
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
    void updateAllTaskCounts(const QHash<int, std::pair<int, int>>& countsByProject);
    std::optional<Project> getProjectById(int projectId) const;
    const std::vector<Project>& projects() const { return m_projects; }

private:
    std::vector<Project> m_projects;
};

} // namespace Beacon::Tasks

#endif // PROJECTLISTMODEL_H
