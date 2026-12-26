#include "projectlistmodel.h"
#include <utility>

namespace Beacon::Tasks
{

ProjectListModel::ProjectListModel(QObject* parent)
    : QAbstractListModel(parent)
{
}

QHash<int, QByteArray> ProjectListModel::roleNames() const
{
    QHash<int, QByteArray> roles;
    roles[projectIdRole] = "projectId";
    roles[nameRole] = "name";
    roles[colorHexRole] = "colorHex";
    roles[sortOrderRole] = "sortOrder";
    roles[totalTaskCountRole] = "totalTaskCount";
    roles[completedTaskCountRole] = "completedTaskCount";
    return roles;
}

int ProjectListModel::rowCount(const QModelIndex& parent) const
{
    if (parent.isValid()) return 0;

    return static_cast<int>(m_projects.size());
}

QVariant ProjectListModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(m_projects.size()))
        return {};

    const Project& project = m_projects[static_cast<size_t>(index.row())];

    switch (role)
    {
        case projectIdRole:
            return project.projectId;
        case nameRole:
            return project.name;
        case colorHexRole:
            return project.colorHex;
        case sortOrderRole:
            return project.sortOrder;
        case totalTaskCountRole:
            return project.totalTaskCount;
        case completedTaskCountRole:
            return project.completedTaskCount;
        default:
            return {};
    }
}

void ProjectListModel::setProjects(std::vector<Project> projects)
{
    beginResetModel();
    m_projects = std::move(projects);
    endResetModel();
}

bool ProjectListModel::addProject(const Project &project)
{
    if (project.projectId <= 0) return false;

    for (const auto& p : m_projects)
    {
        if (p.projectId == project.projectId) return false;
    }

    int newRow = static_cast<int>(m_projects.size());

    beginInsertRows(QModelIndex(), newRow, newRow);
    m_projects.push_back(project);
    endInsertRows();

    return true;
}

bool ProjectListModel::updateProject(int projectId, const QString &name, const QString &colorHex)
{
    if (projectId <= 0) return false;

    for (size_t i = 0; i < m_projects.size(); ++i)
    {
        if (m_projects[i].projectId == projectId)
        {
            m_projects[i].name = name;
            m_projects[i].colorHex = colorHex;

            QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {nameRole, colorHexRole});

            return true;
        }
    }

    return false;
}

bool ProjectListModel::removeProject(int projectId)
{
    if (projectId <= 0) return false;

    for (size_t i = 0; i < m_projects.size(); ++i)
    {
        if (m_projects[i].projectId == projectId)
        {
            int row = static_cast<int>(i);
            beginRemoveRows(QModelIndex(), row, row);
            m_projects.erase(m_projects.begin() + row);
            endRemoveRows();

            return true;
        }
    }

    return false;
}

void ProjectListModel::updateTaskCounts(int projectId, int totalCount, int completedCount)
{
    if (projectId <= 0) return;

    for (size_t i = 0; i < m_projects.size(); ++i)
    {
        if (m_projects[i].projectId == projectId)
        {
            if (m_projects[i].totalTaskCount == totalCount && m_projects[i].completedTaskCount == completedCount)
                return;

            m_projects[i].totalTaskCount = totalCount;
            m_projects[i].completedTaskCount = completedCount;

            QModelIndex modelIndex = index(static_cast<int>(i));
            emit dataChanged(modelIndex, modelIndex, {totalTaskCountRole, completedTaskCountRole});

            return;
        }
    }
}

void ProjectListModel::updateAllTaskCounts(const QHash<int, std::pair<int, int>>& countsByProject)
{
    int firstChanged = -1;
    int lastChanged = -1;
    for (size_t i = 0; i < m_projects.size(); ++i)
    {
        const auto [total, completed] = countsByProject.value(m_projects[i].projectId, std::pair{0, 0});
        if (m_projects[i].totalTaskCount != total || m_projects[i].completedTaskCount != completed)
        {
            m_projects[i].totalTaskCount = total;
            m_projects[i].completedTaskCount = completed;
            const int row = static_cast<int>(i);
            if (firstChanged < 0) firstChanged = row;
            lastChanged = row;
        }
    }

    if (firstChanged >= 0)
    {
        emit dataChanged(index(firstChanged), index(lastChanged), {totalTaskCountRole, completedTaskCountRole});
    }
}

std::optional<Project> ProjectListModel::getProjectById(int projectId) const
{
    if (projectId <= 0) return std::nullopt;

    for (const auto& project : m_projects)
    {
        if (project.projectId == projectId) return project;
    }

    return std::nullopt;
}

}