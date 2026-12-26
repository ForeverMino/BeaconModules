#ifndef TASKTYPES_H
#define TASKTYPES_H

#include <QDateTime>
#include <QString>
#include <cstdint>
#include <vector>

namespace Beacon::Tasks
{
    // --- Enums & Conversions ---
    enum class Priority : std::uint8_t { Low = 0, Medium = 1, High = 2 };
    enum class RecurrenceRule : std::uint8_t { None = 0, Daily = 1, Weekdays = 2, Weekly = 3, Monthly = 4 };

    inline QString priorityToString(Priority priority)
    {
        switch (priority)
        {
            case Priority::Low:
                return QStringLiteral("Low");
            case Priority::Medium:
                return QStringLiteral("Medium");
            case Priority::High:
                return QStringLiteral("High");
        }
        return QStringLiteral("Low");
    }

    inline Priority priorityFromInt(int value)
    {
        if (value <= 0)
        {
            return Priority::Low;
        }
        if (value == 1)
        {
            return Priority::Medium;
        }
        return Priority::High;
    }

    inline QString recurrenceToString(RecurrenceRule rule)
    {
        switch (rule)
        {
            case RecurrenceRule::None:
                return QStringLiteral("None");
            case RecurrenceRule::Daily:
                return QStringLiteral("Daily");
            case RecurrenceRule::Weekdays:
                return QStringLiteral("Weekdays");
            case RecurrenceRule::Weekly:
                return QStringLiteral("Weekly");
            case RecurrenceRule::Monthly:
                return QStringLiteral("Monthly");
        }
        return QStringLiteral("None");
    }

    inline RecurrenceRule recurrenceFromInt(int value)
    {
        if (value <= 0)
        {
            return RecurrenceRule::None;
        }
        if (value == 1)
        {
            return RecurrenceRule::Daily;
        }
        if (value == 2)
        {
            return RecurrenceRule::Weekdays;
        }
        if (value == 3)
        {
            return RecurrenceRule::Weekly;
        }
        return RecurrenceRule::Monthly;
    }

    inline QDate nextOccurrenceDate(const QDate& baseDate, RecurrenceRule rule,
                                    const QDate& minDate = QDate::currentDate())
    {
        if (rule == RecurrenceRule::None) return QDate{};

        QDate start = baseDate.isValid() ? baseDate : minDate;
        auto advanceOnce = [&](QDate d) {
            switch (rule)
            {
                case RecurrenceRule::Daily:
                    return d.addDays(1);
                case RecurrenceRule::Weekdays:
                    d = d.addDays(1);
                    while (d.dayOfWeek() >= 6) d = d.addDays(1);
                    return d;
                case RecurrenceRule::Weekly:
                    return d.addDays(7);
                case RecurrenceRule::Monthly:
                    return d.addMonths(1);
                case RecurrenceRule::None:
                    return d;
            }
            return d;
        };

        start = advanceOnce(start);
        while (start <= minDate)
        {
            start = advanceOnce(start);
        }

        return start;
    }

    // --- Domain Structs ---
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

        bool isOverdue(const QDate today) const { return !isCompleted && dueDate.isValid() && dueDate < today; }
        bool isOverdue() const { return isOverdue(QDate::currentDate()); }

        bool isToday(const QDate today) const
        {
            return !isCompleted && ((scheduledDate.isValid() && scheduledDate <= today)
                                    || (dueDate.isValid() && dueDate <= today));
        }
        bool isToday() const { return isToday(QDate::currentDate()); }

        bool isUpcoming(const QDate today) const
        {
            return !isCompleted && !isToday(today)
                && ((scheduledDate.isValid() && scheduledDate > today)
                    || (dueDate.isValid() && dueDate > today));
        }
        bool isUpcoming() const { return isUpcoming(QDate::currentDate()); }

        bool isInbox() const
        {
            return !isCompleted && projectId <= 0 && !scheduledDate.isValid() && !dueDate.isValid();
        }
    };
}

#endif // TASKTYPES_H
