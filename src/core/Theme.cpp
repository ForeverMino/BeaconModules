#include "src/core/Theme.h"
#include <QSettings>
#include <QVariantMap>
#include "src/core/Palettes.h"

namespace Beacon::Core
{

Theme::Theme(QObject* parent)
    : QObject(parent)
{
    QSettings settings;
    m_isDarkMode = settings.value(QStringLiteral("theme/darkMode"), false).toBool();
    m_activePalette = settings.value(QStringLiteral("theme/activePalette"), QStringLiteral("Teal")).toString();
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
    if (m_activePalette != palette)
    {
        m_activePalette = palette;
        QSettings settings;
        settings.setValue(QStringLiteral("theme/activePalette"), m_activePalette);
        emit paletteChanged();
        emit colorsChanged();
    }
}

QVariantList Theme::availablePalettes() const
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
    return m_isDarkMode ? QColor(QStringLiteral("#18191A")) : QColor(QStringLiteral("#F4EFE6"));
}

QColor Theme::surface() const
{
    return m_isDarkMode ? QColor(QStringLiteral("#232528")) : QColor(QStringLiteral("#FDFBF7"));
}

QColor Theme::surfaceAlt() const
{
    return m_isDarkMode ? QColor(QStringLiteral("#2C2F33")) : QColor(QStringLiteral("#EAE3D5"));
}

QColor Theme::border() const
{
    return m_isDarkMode ? QColor(QStringLiteral("#3F434A")) : QColor(QStringLiteral("#262422"));
}

QColor Theme::shadow() const
{
    return m_isDarkMode ? QColor(0, 0, 0, 220) : QColor(38, 36, 34, 45);
}

QColor Theme::textPrimary() const
{
    return m_isDarkMode ? QColor(QStringLiteral("#F2EFEA")) : QColor(QStringLiteral("#262422"));
}

QColor Theme::textSecondary() const
{
    return m_isDarkMode ? QColor(QStringLiteral("#9DA2A6")) : QColor(QStringLiteral("#736E67"));
}

QColor Theme::accent() const
{
    const auto& palettes = getAvailablePalettes();
    for (const auto& p : palettes)
    {
        if (p.name == m_activePalette)
        {
            return p.accent;
        }
    }
    return palettes.first().accent;
}

} // namespace Beacon::Core
