#include "taskrepository.h"
#include "databasemanager.h"

#include <QDate>
#include <QDateTime>
#include <QDebug>
#include <QMetaType>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
#include <utility>

namespace Beacon::Tasks
{

namespace
{
QVariant nullableProjectId(int projectId)
{
    return (projectId > 0) ? QVariant(projectId) : QVariant(QMetaType(QMetaType::Int));
}

QString nonNullText(const QString& value)
{
    return value.isNull() ? QStringLiteral("") : value;
}
} // namespace

bool TaskRepository::initialize()
{
    if (!Beacon::DatabaseManager::initialize())
    {
        return false;
    }

    QSqlDatabase db = Beacon::DatabaseManager::database();
    QSqlQuery query(db);

    if (!query.exec(QStringLiteral(
            "CREATE TABLE IF NOT EXISTS projects ("
            "projectId INTEGER PRIMARY KEY AUTOINCREMENT,"
            "name TEXT NOT NULL,"
            "colorHex TEXT NOT NULL DEFAULT '#2E8B82',"
            "sortOrder INTEGER NOT NULL DEFAULT 0,"
            "createdAt TEXT NOT NULL"
            ")")))
    {
        qWarning() << "TaskRepository: failed creating projects table:" << query.lastError().text();
        return false;
    }

    if (!query.exec(QStringLiteral(
            "CREATE TABLE IF NOT EXISTS tasks ("
            "taskId INTEGER PRIMARY KEY AUTOINCREMENT,"
            "projectId INTEGER NULL,"
            "title TEXT NOT NULL,"
            "description TEXT NOT NULL DEFAULT '',"
            "priority INTEGER NOT NULL DEFAULT 1,"
            "categoryTag TEXT NOT NULL DEFAULT 'General',"
            "colorHex TEXT NOT NULL DEFAULT '',"
            "scheduledDate TEXT NOT NULL DEFAULT '',"
            "dueDate TEXT NOT NULL DEFAULT '',"
            "isCompleted INTEGER NOT NULL DEFAULT 0,"
            "completedAt TEXT NOT NULL DEFAULT '',"
            "sortOrder INTEGER NOT NULL DEFAULT 0,"
            "createdAt TEXT NOT NULL,"
            "updatedAt TEXT NOT NULL,"
            "FOREIGN KEY (projectId) REFERENCES projects(projectId) ON DELETE SET NULL"
            ")")))
    {
        qWarning() << "TaskRepository: failed creating tasks table:" << query.lastError().text();
        return false;
    }

    if (!query.exec(QStringLiteral(
            "CREATE TABLE IF NOT EXISTS task_subtasks ("
            "subtaskId INTEGER PRIMARY KEY AUTOINCREMENT,"
            "taskId INTEGER NOT NULL,"
            "title TEXT NOT NULL,"
            "isCompleted INTEGER NOT NULL DEFAULT 0,"
            "sortOrder INTEGER NOT NULL DEFAULT 0,"
            "FOREIGN KEY (taskId) REFERENCES tasks(taskId) ON DELETE CASCADE"
            ")")))
    {
        qWarning() << "TaskRepository: failed creating task_subtasks table:" << query.lastError().text();
        return false;
    }

    // Idempotent migration for existing databases created before colorHex existed
    bool hasColorHex = false;
    if (query.exec(QStringLiteral("PRAGMA table_info(tasks)")))
    {
        while (query.next())
        {
            if (query.value(1).toString() == QStringLiteral("colorHex"))
            {
                hasColorHex = true;
                break;
            }
        }
    }
    if (!hasColorHex)
    {
        if (!query.exec(QStringLiteral("ALTER TABLE tasks ADD COLUMN colorHex TEXT NOT NULL DEFAULT ''")))
        {
            qWarning() << "TaskRepository: failed migrating tasks.colorHex:" << query.lastError().text();
        }
    }

    query.exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_tasks_project ON tasks(projectId)"));
    query.exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_tasks_completed_due ON tasks(isCompleted, dueDate, scheduledDate)"));
    query.exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_task_subtasks_task ON task_subtasks(taskId, sortOrder)"));

    return true;
}

std::vector<Project> TaskRepository::loadAllProjects() const
{
    std::vector<Project> result;

    QSqlDatabase db = Beacon::DatabaseManager::database();
    QSqlQuery query(db);

    if (!query.exec(QStringLiteral(
            "SELECT p.projectId, p.name, p.colorHex, p.sortOrder, p.createdAt, "
            "COUNT(t.taskId) AS totalTasks, "
            "COALESCE(SUM(CASE WHEN t.isCompleted != 0 THEN 1 ELSE 0 END), 0) AS completedTasks "
            "FROM projects p "
            "LEFT JOIN tasks t ON t.projectId = p.projectId "
            "GROUP BY p.projectId "
            "ORDER BY p.sortOrder ASC, p.projectId ASC")))
    {
        qWarning() << "TaskRepository::loadAllProjects:" << query.lastError().text();
        return result;
    }

    while (query.next())
    {
        Project project;
        project.projectId = query.value(0).toInt();
        project.name = query.value(1).toString();
        project.colorHex = query.value(2).toString();
        project.sortOrder = query.value(3).toInt();
        project.createdAt = QDateTime::fromString(query.value(4).toString(), Qt::ISODate);
        project.totalTaskCount = query.value(5).toInt();
        project.completedTaskCount = query.value(6).toInt();
        result.push_back(std::move(project));
    }

    return result;
}

int TaskRepository::insertProject(const Project& project)
{
    QSqlDatabase db = Beacon::DatabaseManager::database();
    QSqlQuery query(db);

    query.prepare(QStringLiteral(
        "INSERT INTO projects (name, colorHex, sortOrder, createdAt) "
        "VALUES (:name, :colorHex, :sortOrder, :createdAt)"));
    query.bindValue(QStringLiteral(":name"), project.name.trimmed());
    query.bindValue(QStringLiteral(":colorHex"), project.colorHex);
    query.bindValue(QStringLiteral(":sortOrder"), project.sortOrder);
    query.bindValue(QStringLiteral(":createdAt"), project.createdAt.toString(Qt::ISODate));

    if (!query.exec())
    {
        qWarning() << "TaskRepository::insertProject:" << query.lastError().text();
        return -1;
    }

    return query.lastInsertId().toInt();
}

bool TaskRepository::updateProject(const Project& project)
{
    QSqlDatabase db = Beacon::DatabaseManager::database();
    QSqlQuery query(db);

    query.prepare(QStringLiteral(
        "UPDATE projects SET name = :name, colorHex = :colorHex, sortOrder = :sortOrder "
        "WHERE projectId = :projectId"));
    query.bindValue(QStringLiteral(":projectId"), project.projectId);
    query.bindValue(QStringLiteral(":name"), project.name.trimmed());
    query.bindValue(QStringLiteral(":colorHex"), project.colorHex);
    query.bindValue(QStringLiteral(":sortOrder"), project.sortOrder);

    if (!query.exec())
    {
        qWarning() << "TaskRepository::updateProject:" << query.lastError().text();
        return false;
    }

    return true;
}

bool TaskRepository::deleteProject(int projectId)
{
    QSqlDatabase db = Beacon::DatabaseManager::database();
    QSqlQuery query(db);

    query.prepare(QStringLiteral("DELETE FROM projects WHERE projectId = :projectId"));
    query.bindValue(QStringLiteral(":projectId"), projectId);

    if (!query.exec())
    {
        qWarning() << "TaskRepository::deleteProject:" << query.lastError().text();
        return false;
    }

    return true;
}

QHash<int, SubtaskSummary> TaskRepository::loadSubtaskSummaries() const
{
    QHash<int, SubtaskSummary> summaries;

    QSqlDatabase db = Beacon::DatabaseManager::database();
    QSqlQuery query(db);

    if (!query.exec(QStringLiteral(
            "SELECT taskId, COUNT(*), COALESCE(SUM(CASE WHEN isCompleted != 0 THEN 1 ELSE 0 END), 0) "
            "FROM task_subtasks GROUP BY taskId")))
    {
        qWarning() << "TaskRepository::loadSubtaskSummaries:" << query.lastError().text();
        return summaries;
    }

    while (query.next())
    {
        SubtaskSummary summary;
        summary.total = query.value(1).toInt();
        summary.completed = query.value(2).toInt();
        summaries.insert(query.value(0).toInt(), summary);
    }

    return summaries;
}

std::vector<Task> TaskRepository::loadAllTasks() const
{
    std::vector<Task> result;
    const QHash<int, SubtaskSummary> subtaskCounts = loadSubtaskSummaries();

    QSqlDatabase db = Beacon::DatabaseManager::database();
    QSqlQuery query(db);

    if (!query.exec(QStringLiteral(
            "SELECT taskId, projectId, title, description, priority, categoryTag, colorHex, "
            "scheduledDate, dueDate, isCompleted, completedAt, sortOrder, createdAt, updatedAt "
            "FROM tasks ORDER BY sortOrder ASC, taskId ASC")))
    {
        qWarning() << "TaskRepository::loadAllTasks:" << query.lastError().text();
        return result;
    }

    while (query.next())
    {
        Task task;
        task.taskId = query.value(0).toInt();
        task.projectId = query.value(1).isNull() ? 0 : query.value(1).toInt();
        task.title = query.value(2).toString();
        task.description = query.value(3).toString();
        task.priority = priorityFromInt(query.value(4).toInt());
        task.categoryTag = query.value(5).toString();
        if (task.categoryTag.trimmed().isEmpty())
        {
            task.categoryTag = QStringLiteral("General");
        }
        task.colorHex = query.value(6).toString().trimmed();

        const QString scheduledStr = query.value(7).toString();
        if (!scheduledStr.isEmpty())
        {
            task.scheduledDate = QDate::fromString(scheduledStr, Qt::ISODate);
        }

        const QString dueStr = query.value(8).toString();
        if (!dueStr.isEmpty())
        {
            task.dueDate = QDate::fromString(dueStr, Qt::ISODate);
        }

        task.isCompleted = query.value(9).toInt() != 0;

        const QString completedStr = query.value(10).toString();
        if (!completedStr.isEmpty())
        {
            task.completedAt = QDateTime::fromString(completedStr, Qt::ISODate);
        }

        task.sortOrder = query.value(11).toInt();
        task.createdAt = QDateTime::fromString(query.value(12).toString(), Qt::ISODate);
        task.updatedAt = QDateTime::fromString(query.value(13).toString(), Qt::ISODate);

        if (const auto it = subtaskCounts.find(task.taskId); it != subtaskCounts.end())
        {
            task.subtaskCount = it.value().total;
            task.completedSubtaskCount = it.value().completed;
        }

        result.push_back(std::move(task));
    }

    return result;
}

int TaskRepository::insertTask(const Task& task)
{
    QSqlDatabase db = Beacon::DatabaseManager::database();
    QSqlQuery query(db);

    query.prepare(QStringLiteral(
        "INSERT INTO tasks (projectId, title, description, priority, categoryTag, colorHex, "
        "scheduledDate, dueDate, isCompleted, completedAt, sortOrder, createdAt, updatedAt) "
        "VALUES (:projectId, :title, :description, :priority, :categoryTag, :colorHex, "
        ":scheduledDate, :dueDate, :isCompleted, :completedAt, :sortOrder, :createdAt, :updatedAt)"));

    query.bindValue(QStringLiteral(":projectId"), nullableProjectId(task.projectId));
    query.bindValue(QStringLiteral(":title"), nonNullText(task.title.trimmed()));
    query.bindValue(QStringLiteral(":description"), nonNullText(task.description));
    query.bindValue(QStringLiteral(":priority"), static_cast<int>(task.priority));
    query.bindValue(QStringLiteral(":categoryTag"), nonNullText(task.categoryTag));
    query.bindValue(QStringLiteral(":colorHex"), nonNullText(task.colorHex.trimmed()));
    query.bindValue(QStringLiteral(":scheduledDate"), task.scheduledDate.isValid() ? task.scheduledDate.toString(Qt::ISODate) : QStringLiteral(""));
    query.bindValue(QStringLiteral(":dueDate"), task.dueDate.isValid() ? task.dueDate.toString(Qt::ISODate) : QStringLiteral(""));
    query.bindValue(QStringLiteral(":isCompleted"), task.isCompleted ? 1 : 0);
    query.bindValue(QStringLiteral(":completedAt"), task.completedAt.isValid() ? task.completedAt.toString(Qt::ISODate) : QStringLiteral(""));
    query.bindValue(QStringLiteral(":sortOrder"), task.sortOrder);
    query.bindValue(QStringLiteral(":createdAt"), nonNullText(task.createdAt.toString(Qt::ISODate)));
    query.bindValue(QStringLiteral(":updatedAt"), nonNullText(task.updatedAt.toString(Qt::ISODate)));

    if (!query.exec())
    {
        qWarning() << "TaskRepository::insertTask:" << query.lastError().text();
        return -1;
    }

    return query.lastInsertId().toInt();
}

bool TaskRepository::updateTask(const Task& task)
{
    QSqlDatabase db = Beacon::DatabaseManager::database();
    QSqlQuery query(db);

    query.prepare(QStringLiteral(
        "UPDATE tasks SET projectId = :projectId, title = :title, description = :description, "
        "priority = :priority, categoryTag = :categoryTag, colorHex = :colorHex, scheduledDate = :scheduledDate, "
        "dueDate = :dueDate, isCompleted = :isCompleted, completedAt = :completedAt, "
        "sortOrder = :sortOrder, updatedAt = :updatedAt "
        "WHERE taskId = :taskId"));

    query.bindValue(QStringLiteral(":taskId"), task.taskId);
    query.bindValue(QStringLiteral(":projectId"), nullableProjectId(task.projectId));
    query.bindValue(QStringLiteral(":title"), nonNullText(task.title.trimmed()));
    query.bindValue(QStringLiteral(":description"), nonNullText(task.description));
    query.bindValue(QStringLiteral(":priority"), static_cast<int>(task.priority));
    query.bindValue(QStringLiteral(":categoryTag"), nonNullText(task.categoryTag));
    query.bindValue(QStringLiteral(":colorHex"), nonNullText(task.colorHex.trimmed()));
    query.bindValue(QStringLiteral(":scheduledDate"), task.scheduledDate.isValid() ? task.scheduledDate.toString(Qt::ISODate) : QStringLiteral(""));
    query.bindValue(QStringLiteral(":dueDate"), task.dueDate.isValid() ? task.dueDate.toString(Qt::ISODate) : QStringLiteral(""));
    query.bindValue(QStringLiteral(":isCompleted"), task.isCompleted ? 1 : 0);
    query.bindValue(QStringLiteral(":completedAt"), task.completedAt.isValid() ? task.completedAt.toString(Qt::ISODate) : QStringLiteral(""));
    query.bindValue(QStringLiteral(":sortOrder"), task.sortOrder);
    query.bindValue(QStringLiteral(":updatedAt"), nonNullText(task.updatedAt.toString(Qt::ISODate)));

    if (!query.exec())
    {
        qWarning() << "TaskRepository::updateTask:" << query.lastError().text();
        return false;
    }

    return true;
}

bool TaskRepository::deleteTask(int taskId)
{
    QSqlDatabase db = Beacon::DatabaseManager::database();
    QSqlQuery query(db);

    query.prepare(QStringLiteral("DELETE FROM tasks WHERE taskId = :taskId"));
    query.bindValue(QStringLiteral(":taskId"), taskId);

    if (!query.exec())
    {
        qWarning() << "TaskRepository::deleteTask:" << query.lastError().text();
        return false;
    }

    return true;
}

bool TaskRepository::deleteCompletedTasks()
{
    QSqlDatabase db = Beacon::DatabaseManager::database();
    QSqlQuery query(db);

    if (!query.exec(QStringLiteral("DELETE FROM tasks WHERE isCompleted != 0")))
    {
        qWarning() << "TaskRepository::deleteCompletedTasks:" << query.lastError().text();
        return false;
    }

    return true;
}

std::vector<Subtask> TaskRepository::loadSubtasksForTask(int taskId) const
{
    std::vector<Subtask> result;

    QSqlDatabase db = Beacon::DatabaseManager::database();
    QSqlQuery query(db);

    query.prepare(QStringLiteral(
        "SELECT subtaskId, taskId, title, isCompleted, sortOrder "
        "FROM task_subtasks WHERE taskId = :taskId "
        "ORDER BY sortOrder ASC, subtaskId ASC"));
    query.bindValue(QStringLiteral(":taskId"), taskId);

    if (!query.exec())
    {
        qWarning() << "TaskRepository::loadSubtasksForTask:" << query.lastError().text();
        return result;
    }

    while (query.next())
    {
        Subtask sub;
        sub.subtaskId = query.value(0).toInt();
        sub.taskId = query.value(1).toInt();
        sub.title = query.value(2).toString();
        sub.isCompleted = query.value(3).toInt() != 0;
        sub.sortOrder = query.value(4).toInt();
        result.push_back(std::move(sub));
    }

    return result;
}

int TaskRepository::insertSubtask(const Subtask& subtask)
{
    QSqlDatabase db = Beacon::DatabaseManager::database();
    QSqlQuery query(db);

    query.prepare(QStringLiteral(
        "INSERT INTO task_subtasks (taskId, title, isCompleted, sortOrder) "
        "VALUES (:taskId, :title, :isCompleted, :sortOrder)"));
    query.bindValue(QStringLiteral(":taskId"), subtask.taskId);
    query.bindValue(QStringLiteral(":title"), subtask.title.trimmed());
    query.bindValue(QStringLiteral(":isCompleted"), subtask.isCompleted ? 1 : 0);
    query.bindValue(QStringLiteral(":sortOrder"), subtask.sortOrder);

    if (!query.exec())
    {
        qWarning() << "TaskRepository::insertSubtask:" << query.lastError().text();
        return -1;
    }

    return query.lastInsertId().toInt();
}

bool TaskRepository::updateSubtask(const Subtask& subtask)
{
    QSqlDatabase db = Beacon::DatabaseManager::database();
    QSqlQuery query(db);

    query.prepare(QStringLiteral(
        "UPDATE task_subtasks SET title = :title, isCompleted = :isCompleted, sortOrder = :sortOrder "
        "WHERE subtaskId = :subtaskId"));
    query.bindValue(QStringLiteral(":subtaskId"), subtask.subtaskId);
    query.bindValue(QStringLiteral(":title"), subtask.title.trimmed());
    query.bindValue(QStringLiteral(":isCompleted"), subtask.isCompleted ? 1 : 0);
    query.bindValue(QStringLiteral(":sortOrder"), subtask.sortOrder);

    if (!query.exec())
    {
        qWarning() << "TaskRepository::updateSubtask:" << query.lastError().text();
        return false;
    }

    return true;
}

bool TaskRepository::deleteSubtask(int subtaskId)
{
    QSqlDatabase db = Beacon::DatabaseManager::database();
    QSqlQuery query(db);

    query.prepare(QStringLiteral("DELETE FROM task_subtasks WHERE subtaskId = :subtaskId"));
    query.bindValue(QStringLiteral(":subtaskId"), subtaskId);

    if (!query.exec())
    {
        qWarning() << "TaskRepository::deleteSubtask:" << query.lastError().text();
        return false;
    }

    return true;
}

} // namespace Beacon::Tasks
