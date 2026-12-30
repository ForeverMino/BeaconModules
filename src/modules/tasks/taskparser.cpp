#include "taskparser.h"
#include <QRegularExpression>
#include <QStringList>
#include <algorithm>
#include <cmath>

namespace Beacon::Tasks
{
    namespace
    {
        int weekdayFromToken(const QString& lower)
        {
            if (lower == QStringLiteral("mon") || lower == QStringLiteral("monday")) return 1;
            if (lower == QStringLiteral("tue") || lower == QStringLiteral("tues") || lower == QStringLiteral("tuesday")) return 2;
            if (lower == QStringLiteral("wed") || lower == QStringLiteral("wednesday")) return 3;
            if (lower == QStringLiteral("thu") || lower == QStringLiteral("thur") || lower == QStringLiteral("thurs") || lower == QStringLiteral("thursday")) return 4;
            if (lower == QStringLiteral("fri") || lower == QStringLiteral("friday")) return 5;
            if (lower == QStringLiteral("sat") || lower == QStringLiteral("saturday")) return 6;
            if (lower == QStringLiteral("sun") || lower == QStringLiteral("sunday")) return 7;
            return 0;
        }

        QDate parseDateToken(const QString& lower, const QDate& base)
        {
            if (lower == QStringLiteral("today") || lower == QStringLiteral("tod"))
            {
                return base;
            }
            if (lower == QStringLiteral("tomorrow") || lower == QStringLiteral("tmr") || lower == QStringLiteral("tom"))
            {
                return base.addDays(1);
            }

            if (const int targetDow = weekdayFromToken(lower); targetDow > 0)
            {
                int delta = (targetDow - base.dayOfWeek() + 7) % 7;
                if (delta == 0) delta = 7;
                return base.addDays(delta);
            }

            if (lower.size() == 10 && lower[4] == QLatin1Char('-') && lower[7] == QLatin1Char('-'))
            {
                const QDate iso = QDate::fromString(lower, Qt::ISODate);
                if (iso.isValid()) return iso;
            }

            return {};
        }

        int parseEffortToken(const QString& lower)
        {
            static const QRegularExpression effortRe(QStringLiteral("^~(\\d+(?:\\.\\d+)?)(m|min|mins|h|hr|hrs)$"));
            const QRegularExpressionMatch match = effortRe.match(lower);
            if (!match.hasMatch()) return 0;

            bool ok = false;
            const double value = match.captured(1).toDouble(&ok);
            if (!ok || value <= 0.0) return 0;

            const QString unit = match.captured(2);
            const double minutes = unit.startsWith(QLatin1Char('h')) ? (value * 60.0) : value;
            if (!std::isfinite(minutes)) return 0;
            return static_cast<int>(std::lround(std::clamp(minutes, 1.0, 10080.0)));
        }
    } // namespace

    ParsedTaskInput TaskParser::parse(const QString& rawInput, const QDate& referenceDate)
    {
        ParsedTaskInput result;
        QStringList titleWords;

        const QDate baseDate = referenceDate.isValid() ? referenceDate : QDate::currentDate();
        static const QRegularExpression wsRe(QStringLiteral("\\s+"));
        const QStringList tokens = rawInput.split(wsRe, Qt::SkipEmptyParts);

        for (qsizetype i = 0; i < tokens.size(); ++i)
        {
            const QString& token = tokens[i];
            const QString lower = token.toLower();

            // 1. Priority (!high / !med / !low / ! / !! / !!!)
            if (lower == QStringLiteral("!high") || lower == QStringLiteral("!h") || lower == QStringLiteral("!!!"))
            {
                result.priority = Priority::High;
                result.hasPriority = true;
                continue;
            }
            if (lower == QStringLiteral("!med") || lower == QStringLiteral("!medium")
                || lower == QStringLiteral("!m") || lower == QStringLiteral("!!"))
            {
                result.priority = Priority::Medium;
                result.hasPriority = true;
                continue;
            }
            if (lower == QStringLiteral("!low") || lower == QStringLiteral("!l") || lower == QStringLiteral("!"))
            {
                result.priority = Priority::Low;
                result.hasPriority = true;
                continue;
            }

            // 2. Category tag (#Work, #Finance, ...)
            if (token.startsWith(QLatin1Char('#')) && token.size() > 1)
            {
                result.categoryTag = token.mid(1);
                continue;
            }

            // 3. Project (@Beacon, ...)
            if (token.startsWith(QLatin1Char('@')) && token.size() > 1)
            {
                result.projectName = token.mid(1);
                continue;
            }

            // 4. Effort estimate (~25m, ~1h, ~1.5h)
            if (lower.startsWith(QLatin1Char('~')))
            {
                if (const int mins = parseEffortToken(lower); mins > 0)
                {
                    result.estimatedMinutes = mins;
                    continue;
                }
            }

            // 5. Recurrence ("every day|weekday|week|month" or single-word daily/weekdays/weekly/monthly)
            if (lower == QStringLiteral("every") && i + 1 < tokens.size())
            {
                const QString nextLower = tokens[i + 1].toLower();
                if (nextLower == QStringLiteral("day") || nextLower == QStringLiteral("daily"))
                {
                    result.recurrenceRule = RecurrenceRule::Daily;
                    ++i;
                    continue;
                }
                if (nextLower == QStringLiteral("weekday") || nextLower == QStringLiteral("weekdays"))
                {
                    result.recurrenceRule = RecurrenceRule::Weekdays;
                    ++i;
                    continue;
                }
                if (nextLower == QStringLiteral("week") || nextLower == QStringLiteral("weekly"))
                {
                    result.recurrenceRule = RecurrenceRule::Weekly;
                    ++i;
                    continue;
                }
                if (nextLower == QStringLiteral("month") || nextLower == QStringLiteral("monthly"))
                {
                    result.recurrenceRule = RecurrenceRule::Monthly;
                    ++i;
                    continue;
                }
            }
            if (lower == QStringLiteral("daily"))
            {
                result.recurrenceRule = RecurrenceRule::Daily;
                continue;
            }
            if (lower == QStringLiteral("weekdays"))
            {
                result.recurrenceRule = RecurrenceRule::Weekdays;
                continue;
            }
            if (lower == QStringLiteral("weekly"))
            {
                result.recurrenceRule = RecurrenceRule::Weekly;
                continue;
            }
            if (lower == QStringLiteral("monthly"))
            {
                result.recurrenceRule = RecurrenceRule::Monthly;
                continue;
            }

            // 6. Due date ("due:tomorrow", "due:2026-12-25", or "due tomorrow" / "due next week")
            if (lower.startsWith(QStringLiteral("due:")) && lower.size() > 4)
            {
                if (const QDate parsed = parseDateToken(lower.mid(4), baseDate); parsed.isValid())
                {
                    result.dueDate = parsed;
                    continue;
                }
            }
            if (lower == QStringLiteral("due") && i + 1 < tokens.size())
            {
                const QString nextLower = tokens[i + 1].toLower();
                if (nextLower == QStringLiteral("next") && i + 2 < tokens.size())
                {
                    const QString afterNext = tokens[i + 2].toLower();
                    if (afterNext == QStringLiteral("week"))
                    {
                        result.dueDate = baseDate.addDays(7);
                        i += 2;
                        continue;
                    }
                    if (const int targetDow = weekdayFromToken(afterNext); targetDow > 0)
                    {
                        const int delta = (targetDow - baseDate.dayOfWeek() + 7) % 7;
                        result.dueDate = baseDate.addDays(delta == 0 ? 7 : delta);
                        i += 2;
                        continue;
                    }
                }
                if (const QDate parsed = parseDateToken(nextLower, baseDate); parsed.isValid())
                {
                    result.dueDate = parsed;
                    ++i;
                    continue;
                }
            }

            // 7. Scheduled date ("next week", "next fri", "today", "tomorrow", "fri", "2026-12-25")
            if (lower == QStringLiteral("next") && i + 1 < tokens.size())
            {
                const QString nextLower = tokens[i + 1].toLower();
                if (nextLower == QStringLiteral("week"))
                {
                    result.scheduledDate = baseDate.addDays(7);
                    ++i;
                    continue;
                }
                if (const int targetDow = weekdayFromToken(nextLower); targetDow > 0)
                {
                    const int delta = (targetDow - baseDate.dayOfWeek() + 7) % 7;
                    result.scheduledDate = baseDate.addDays(delta == 0 ? 7 : delta);
                    ++i;
                    continue;
                }
            }
            if (const QDate parsed = parseDateToken(lower, baseDate); parsed.isValid())
            {
                result.scheduledDate = parsed;
                continue;
            }

            // 8. Normal word -> keep in clean title
            titleWords.append(token);
        }

        result.cleanTitle = titleWords.join(QLatin1Char(' '));
        return result;
    }
} // namespace Beacon::Tasks
