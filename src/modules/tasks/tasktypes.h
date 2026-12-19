#ifndef TASKTYPES_H
#define TASKTYPES_H

#include <QDate>
#include <QDateTime>
#include <QString>

namespace Beacon::Tasks
{
enum class Priority { Low = 0, Medium = 1, High = 2 };

inline QString priorityToString(Priority priority)
{
    switch(priority)
    {
        case Priority::Low:
            return "Low";
        case Priority::Medium:
            return "Medium";
        case Priority::High:
            return "High";
        default:
            return "Low";
    }


}

inline Priority priorityFromInt(int value)
{
    if(value <= 0 )
    {
        return Priority::Low;
    }
    else if(value == 1)
    {
        return Priority::Medium;
    }
    else if(value >= 2)
    {
        return Priority::High;
    }

    return Priority::Medium;
}

struct Project
{
    int projectId{0};
    QString name;
    QString colorHex{QStringLiteral("#2E8B82")};
    int sortOrder{0};
    QDateTime createdAt;
    int totalTaskCount{0};
    int completedTaskCount{0};
};

struct Subtask
{
    int subtaskId{0};
    int taskId{0};
    QString title;
    bool isCompleted{false};
    int sortOrder{0};
};

struct SubtaskSummary
{
    int total{0};
    int completed{0};
};

struct CustomTab
{
    QString tabId;
    QString name;
    QString iconName{QStringLiteral("target")};
    QString colorHex{QStringLiteral("#2E8B82")};
    int priorityFilter{-1};
    QString categoryFilter;
    int projectId{0};
    bool overdueOnly{false};
};

struct Task
{
    int taskId{0};
    int projectId{0};
    QString title;
    QString description;
    Priority priority{Priority::Medium};
    QString categoryTag{QStringLiteral("General")};
    QString colorHex;
    QDate scheduledDate;
    QDate dueDate;
    bool isCompleted{false};
    QDateTime completedAt;
    QDateTime createdAt;
    QDateTime updatedAt;
    int sortOrder{0};
    int subtaskCount{0};
    int completedSubtaskCount{0};
    bool isOverdue() const { return !isCompleted && dueDate.isValid() && dueDate < QDate::currentDate(); }
    bool isToday() const { return !isCompleted && ((scheduledDate.isValid() && scheduledDate <= QDate::currentDate())
                                                   || (dueDate.isValid() && dueDate <= QDate::currentDate())); }
    bool isUpcoming() const { return !isCompleted && !isToday() && ((scheduledDate.isValid() && scheduledDate > QDate::currentDate()) ||
                                                                    (dueDate.isValid() && dueDate > QDate::currentDate())); }
    bool isInbox() const { return !isCompleted && projectId <= 0 && !scheduledDate.isValid() && !dueDate.isValid();}
};


}

#endif // TASKTYPES_H
