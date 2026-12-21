#ifndef DEBOUNCEDSAVER_H
#define DEBOUNCEDSAVER_H

#include <QObject>
#include <QTimer>
#include <functional>
#include <unordered_set>

namespace Beacon
{
    // Coalesces rapid edits per entity ID and flushes pending saves on idle or destruction.
    class DebouncedSaver : public QObject
    {
        Q_OBJECT

    public:
        explicit DebouncedSaver(std::function<void(int)> saveFn, int delayMs = 400, QObject* parent = nullptr);
        ~DebouncedSaver() override;

        void markDirty(int id);
        void remove(int id);
        void flush();

    private:
        std::unordered_set<int> m_dirtyIds;
        std::function<void(int)> m_saveFn;
        QTimer m_timer;
    };
} // namespace Beacon

#endif // DEBOUNCEDSAVER_H
