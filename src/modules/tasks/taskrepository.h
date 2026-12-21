#ifndef TASKREPOSITORY_H
#define TASKREPOSITORY_H

#include "tasktypes.h"
#include <QHash>
#include <vector>

namespace Beacon::Tasks
{

class TaskRepository
{
public:
    TaskRepository() = default;
    ~TaskRepository() = default;

    bool initialize();

    // Projects CRUD
    std::vector<Project> loadAllProjects() const;
    int insertProject(const Project& project);
    bool updateProject(const Project& project);
    bool deleteProject(int projectId);

    // Tasks CRUD
    std::vector<Task> loadAllTasks() const;
    int insertTask(const Task& task);
    bool updateTask(const Task& task);
    bool deleteTask(int taskId);
    bool deleteCompletedTasks();

    // Subtasks CRUD
    std::vector<Subtask> loadSubtasksForTask(int taskId) const;
    QHash<int, SubtaskSummary> loadSubtaskSummaries() const;
    int insertSubtask(const Subtask& subtask);
    bool updateSubtask(const Subtask& subtask);
    bool deleteSubtask(int subtaskId);

    // Task <-> Notes Links (multi-note support)
    QHash<int, std::vector<int>> loadAllTaskNoteLinks() const;
    bool addTaskNoteLink(int taskId, int noteId);
    bool removeTaskNoteLink(int taskId, int noteId);
};

} // namespace Beacon::Tasks

#endif // TASKREPOSITORY_H
