#include "src/core/Theme.h"
#include <QSettings>
#include <QVariantMap>
#include <algorithm>
#include "src/core/Palettes.h"

namespace Beacon::Core
{

Theme::Theme(QObject* parent)
    : QObject(parent)
{
    const QSettings settings;
    m_isDarkMode = settings.value(QStringLiteral("theme/darkMode"), false).toBool();
    const QString savedPalette = settings.value(QStringLiteral("theme/activePalette"), QStringLiteral("Teal")).toString();

    const auto& palettes = getAvailablePalettes();
    const bool valid = std::ranges::any_of(palettes, [&savedPalette](const Palette& p) {
        return p.name == savedPalette;
    });
    m_activePalette = valid ? savedPalette : palettes.first().name;
    updateCachedAccent();
}

void Theme::updateCachedAccent()
{
    const auto& palettes = getAvailablePalettes();
    for (const auto& p : palettes)
    {
        if (p.name == m_activePalette)
        {
            m_cachedAccent = p.accent;
            return;
        }
    }
    m_cachedAccent = palettes.first().accent;
}

void Theme::setDarkMode(bool dark)
{
    if (m_isDarkMode != dark)
    {
        m_isDarkMode = dark;
        QSettings settings;
        settings.setValue(QStringLiteral("theme/darkMode"), m_isDarkMode);
        emit darkModeChanged();
        emit colorsChanged();
    }
}

void Theme::setActivePalette(const QString& palette)
{
    if (m_activePalette == palette) return;

    const auto& palettes = getAvailablePalettes();
    const bool valid = std::ranges::any_of(palettes, [&palette](const Palette& p) {
        return p.name == palette;
    });
    if (!valid) return;

    m_activePalette = palette;
    updateCachedAccent();
    QSettings settings;
    settings.setValue(QStringLiteral("theme/activePalette"), m_activePalette);
    emit paletteChanged();
    emit colorsChanged();
}

QVariantList Theme::availablePalettes()
{
    QVariantList list;
    const auto& palettes = getAvailablePalettes();
    list.reserve(palettes.size());

    for (const auto& p : palettes)
    {
        QVariantMap map;
        map.insert(QStringLiteral("name"), p.name);
        map.insert(QStringLiteral("color"), p.accent);
        map.insert(QStringLiteral("subtle"), p.subtle);
        list.append(map);
    }
    return list;
}

QColor Theme::background() const
{
    return m_isDarkMode ? QColor(0x14, 0x15, 0x17) : QColor(0xF4, 0xEF, 0xE6);
}

QColor Theme::surface() const
{
    return m_isDarkMode ? QColor(0x20, 0x22, 0x26) : QColor(0xFD, 0xFB, 0xF7);
}

QColor Theme::surfaceAlt() const
{
    return m_isDarkMode ? QColor(0x2B, 0x2E, 0x33) : QColor(0xEA, 0xE3, 0xD5);
}

QColor Theme::border() const
{
    return m_isDarkMode ? QColor(0x46, 0x4A, 0x52) : QColor(0x26, 0x24, 0x22);
}

QColor Theme::shadow() const
{
    return m_isDarkMode ? QColor(0, 0, 0, 230) : QColor(38, 36, 34, 45);
}

QColor Theme::shadowInk() const
{
    return m_isDarkMode ? QColor(0x05, 0x06, 0x07) : QColor(0x26, 0x24, 0x22);
}

QColor Theme::textPrimary() const
{
    return m_isDarkMode ? QColor(0xF2, 0xEF, 0xEA) : QColor(0x26, 0x24, 0x22);
}

QColor Theme::textSecondary() const
{
    return m_isDarkMode ? QColor(0x9D, 0xA2, 0xA6) : QColor(0x73, 0x6E, 0x67);
}

QColor Theme::accent() const
{
    return m_cachedAccent;
}

QColor Theme::success() const
{
    return m_isDarkMode ? QColor(0x6E, 0x95, 0x52) : QColor(0x5F, 0x82, 0x45);
}

QColor Theme::warning() const
{
    return m_isDarkMode ? QColor(0xDE, 0x97, 0x3B) : QColor(0xD4, 0x88, 0x2A);
}

QColor Theme::danger() const
{
    return m_isDarkMode ? QColor(0xE0, 0x7A, 0x62) : QColor(0xD9, 0x6B, 0x52);
}

QColor Theme::info() const
{
    return m_isDarkMode ? QColor(0x54, 0x85, 0xA6) : QColor(0x3E, 0x6B, 0x89);
}

QColor Theme::plum() const
{
    return m_isDarkMode ? QColor(0x91, 0x74, 0xBD) : QColor(0x7B, 0x5E, 0xA7);
}

QColor Theme::slate() const
{
    return m_isDarkMode ? QColor(0x73, 0x84, 0x8E) : QColor(0x5C, 0x6B, 0x73);
}

QColor Theme::successText() const
{
    return m_isDarkMode ? QColor(0x8C, 0xC0, 0x68) : QColor(0x46, 0x66, 0x31);
}

QColor Theme::warningText() const
{
    return m_isDarkMode ? QColor(0xF0, 0xB3, 0x5B) : QColor(0xA6, 0x66, 0x17);
}

QColor Theme::dangerText() const
{
    return m_isDarkMode ? QColor(0xF0, 0x8E, 0x77) : QColor(0xB8, 0x4A, 0x34);
}

QColor Theme::infoText() const
{
    return m_isDarkMode ? QColor(0x7D, 0xB0, 0xD1) : QColor(0x2E, 0x55, 0x70);
}

} // namespace Beacon::Core
