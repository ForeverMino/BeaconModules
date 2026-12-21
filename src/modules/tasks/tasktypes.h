#ifndef TASKTYPES_H
#define TASKTYPES_H

#include <QDate>
#include <QDateTime>
#include <QString>
#include <vector>

namespace Beacon::Tasks
{
    enum class Priority { Low = 0, Medium = 1, High = 2 };
    enum class RecurrenceRule { None = 0, Daily = 1, Weekdays = 2, Weekly = 3, Monthly = 4};


    inline QString priorityToString(Priority priority)
    {
        switch (priority)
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
        if (value <= 0)
        {
            return Priority::Low;
        } else if (value == 1)
        {
            return Priority::Medium;
        } else if (value >= 2)
        {
            return Priority::High;
        }

        return Priority::Medium;
    }

    inline QString recurrenceToString(RecurrenceRule rule)
    {
        if (rule == RecurrenceRule::None)
        {
            return "None";
        }
        else if (rule == RecurrenceRule::Daily)
        {
            return "Daily";
        }
        else if (rule == RecurrenceRule::Weekdays)
        {
            return "Weekdays";
        }
        else if (rule == RecurrenceRule::Weekly)
        {
            return "Weekly";
        }
        else if (rule == RecurrenceRule::Monthly)
        {
            return "Monthly";
        }

        return "None";

    }

    inline RecurrenceRule recurrenceFromInt(int value)
    {
        if (value <= 0)
        {
            return RecurrenceRule::None;
        }
        else if (value == 1)
        {
            return RecurrenceRule::Daily;
        }
        else if (value == 2)
        {
            return RecurrenceRule::Weekdays;
        }
        else if (value == 3)
        {
            return RecurrenceRule::Weekly;
        }
        else if (value >= 4)
        {
            return RecurrenceRule::Monthly;
        }

        return RecurrenceRule::None;
    }

    inline QDate nextOccurrenceDate(const QDate& baseDate, RecurrenceRule rule)
    {
        if (rule == RecurrenceRule::None) return QDate{};

        QDate start = baseDate.isValid() ? baseDate : QDate::currentDate();
        if (rule == RecurrenceRule::Daily)
        {
            start = start.addDays(1);
        }
        else if (rule == RecurrenceRule::Weekdays)
        {
           start = start.addDays(1);

            while (start.dayOfWeek() >= 6)
            {
                start = start.addDays(1);
            }
        }
        else if (rule == RecurrenceRule::Weekly)
        {
            start = start.addDays(7);
        }
        else if (rule == RecurrenceRule::Monthly)
        {
            start = start.addMonths(1);
        }

        return start;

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
        RecurrenceRule recurrenceRule{RecurrenceRule::None};
        int estimatedMinutes{0};
        int focusedMinutes{0};
        int linkedNoteId{0};
        std::vector<int> linkedNoteIds;

        bool isOverdue() const { return !isCompleted && dueDate.isValid() && dueDate < QDate::currentDate(); }

        bool isToday() const
        {
            return !isCompleted && ((scheduledDate.isValid() && scheduledDate <= QDate::currentDate())
                                    || (dueDate.isValid() && dueDate <= QDate::currentDate()));
        }

        bool isUpcoming() const
        {
            return !isCompleted && !isToday() && ((scheduledDate.isValid() && scheduledDate > QDate::currentDate()) ||
                                                  (dueDate.isValid() && dueDate > QDate::currentDate()));
        }

        bool isInbox() const
        {
            return !isCompleted && projectId <= 0 && !scheduledDate.isValid() && !dueDate.isValid();
        }
    };
}

#endif // TASKTYPES_H
