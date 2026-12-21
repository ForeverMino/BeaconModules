#ifndef BEACONMODULES_TASKPARSER_H
#define BEACONMODULES_TASKPARSER_H

#include <QDate>
#include <QString>
#include "tasktypes.h"

namespace Beacon::Tasks
{
    struct ParsedTaskInput
    {
        QString cleanTitle;
        bool hasPriority{false};
        Priority priority{Priority::Medium};
        QString projectName;
        QString categoryTag;
        QDate scheduledDate;
        QDate dueDate;
        RecurrenceRule recurrenceRule{RecurrenceRule::None};
        int estimatedMinutes{0};
    };

   class TaskParser { public: static ParsedTaskInput parse(const QString& rawInput, const QDate& referenceDate = QDate::currentDate());  };

} // Beacon::Tasks

#endif //BEACONMODULES_TASKPARSER_H
