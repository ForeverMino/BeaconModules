#ifndef SUBTASKLISTMODEL_H
#define SUBTASKLISTMODEL_H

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

// Exposes subtasks belonging to the currently expanded/selected task.
class SubtaskListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ANONYMOUS

public:
    explicit SubtaskListModel(QObject* parent = nullptr);

    enum SubtaskRoles : std::uint16_t
    {
        subtaskIdRole = Qt::UserRole + 1,
        taskIdRole,
        titleRole,
        isCompletedRole,
        sortOrderRole
    };

    QHash<int, QByteArray> roleNames() const override;
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

    void setSubtasks(std::vector<Subtask> subtasks);
    void clear();
    bool addSubtask(const Subtask& subtask);
    bool toggleSubtask(int subtaskId);
    bool setSubtaskCompleted(int subtaskId, bool completed);
    bool updateSubtaskTitle(int subtaskId, const QString& title);
    bool removeSubtask(int subtaskId);

    std::optional<Subtask> getSubtaskById(int subtaskId) const;
    SubtaskSummary currentSummary() const;
    const std::vector<Subtask>& subtasks() const { return m_subtasks; }

private:
    std::vector<Subtask> m_subtasks;
};

} // namespace Beacon::Tasks

#endif // SUBTASKLISTMODEL_H
