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

        const QDate floorDate = minDate.isValid() ? minDate : QDate::currentDate();
        const QDate anchor = baseDate.isValid() ? baseDate : floorDate;

        switch (rule)
        {
            case RecurrenceRule::Daily:
            {
                const qint64 days = anchor.daysTo(floorDate);
                return anchor.addDays(days >= 0 ? (days + 1) : 1);
            }
            case RecurrenceRule::Weekdays:
            {
                QDate d = anchor <= floorDate ? floorDate.addDays(1) : anchor.addDays(1);
                while (d.dayOfWeek() >= 6) d = d.addDays(1);
                return d;
            }
            case RecurrenceRule::Weekly:
            {
                const qint64 days = anchor.daysTo(floorDate);
                const qint64 weeks = days >= 0 ? ((days / 7) + 1) : 1;
                return anchor.addDays(weeks * 7);
            }
            case RecurrenceRule::Monthly:
            {
                // Preserve anchor day-of-month across short months (e.g. Jan 31 -> Mar 31, not Mar 28)
                int monthStep = 1;
                if (anchor <= floorDate)
                {
                    monthStep = std::max(1, (floorDate.year() - anchor.year()) * 12
                                            + (floorDate.month() - anchor.month()));
                }
                QDate candidate = anchor.addMonths(monthStep);
                while (candidate <= floorDate)
                {
                    ++monthStep;
                    candidate = anchor.addMonths(monthStep);
                }
                return candidate;
            }
            case RecurrenceRule::None:
                return QDate{};
        }
        return QDate{};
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

    struct FocusSession
    {
        int sessionId{0};
        int taskId{0}; // 0 = Free Focus or deleted task
        QString taskTitle;
        int projectId{0};
        QString categoryTag{QStringLiteral("General")};
        QDateTime startedAt;
        QDateTime endedAt;
        int plannedSeconds{0};
        int elapsedSeconds{0};
        bool completed{false};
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
        int parentTaskId{0};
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
