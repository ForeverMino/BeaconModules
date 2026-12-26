#include "debouncedsaver.h"

#include <utility>

namespace Beacon
{
    DebouncedSaver::DebouncedSaver(std::function<void(int)> saveFn, int delayMs, QObject* parent)
        : QObject(parent), m_saveFn(std::move(saveFn))
    {
        m_timer.setSingleShot(true);
        m_timer.setInterval(delayMs);
        connect(&m_timer, &QTimer::timeout, this, &DebouncedSaver::flush);
    }

    DebouncedSaver::~DebouncedSaver()
    {
        m_timer.stop();
        flush();
    }

    void DebouncedSaver::markDirty(int id)
    {
        if (id > 0)
        {
            m_dirtyIds.insert(id);
            m_timer.start();
        }
    }

    void DebouncedSaver::remove(int id)
    {
        m_dirtyIds.erase(id);
        if (m_dirtyIds.empty())
        {
            m_timer.stop();
        }
    }

    void DebouncedSaver::flush()
    {
        m_timer.stop();
        if (!m_dirtyIds.empty() && m_saveFn)
        {
            std::unordered_set<int> pending;
            pending.swap(m_dirtyIds);

            for (const int id : pending)
            {
                m_saveFn(id);
            }
        }
    }
} // namespace Beacon
