#ifndef TASKREPOSITORY_H
#define TASKREPOSITORY_H

#include "tasktypes.h"
#include <QHash>
#include <vector>

namespace Beacon::Tasks
{

// Stateless SQLite persistence layer for projects, tasks, subtasks, and task-note links.
class TaskRepository
{
public:
    static bool initialize();

    // Projects CRUD
    static std::vector<Project> loadAllProjects();
    static int insertProject(const Project& project);
    static bool updateProject(const Project& project);
    static bool deleteProject(int projectId);

    // Tasks CRUD
    static std::vector<Task> loadAllTasks();
    static int insertTask(const Task& task);
    static bool updateTask(const Task& task);
    static bool updateTaskSortOrders(const std::vector<std::pair<int, int>>& sortOrders);
    static bool deleteTask(int taskId);
    static bool deleteCompletedTasks();

    // Subtasks CRUD
    static std::vector<Subtask> loadSubtasksForTask(int taskId);
    static QHash<int, SubtaskSummary> loadSubtaskSummaries();
    static int nextSubtaskSortOrder(int taskId);
    static int insertSubtask(const Subtask& subtask);
    static bool updateSubtask(const Subtask& subtask);
    static bool deleteSubtask(int subtaskId);

    // Task <-> Notes Links (multi-note support)
    static QHash<int, std::vector<int>> loadAllTaskNoteLinks();
    static bool addTaskNoteLink(int taskId, int noteId);
    static bool removeTaskNoteLink(int taskId, int noteId);
    static bool removeAllLinksForTask(int taskId);
    static bool removeAllLinksForNote(int noteId);

    // Focus / Pomodoro Session History
    static std::vector<FocusSession> loadAllFocusSessions();
    static int insertFocusSession(const FocusSession& session);
    static bool deleteFocusSession(int sessionId);
    static bool relinkFocusSessionsToTask(const std::vector<int>& sessionIds, int taskId);
};

} // namespace Beacon::Tasks

#endif // TASKREPOSITORY_H
