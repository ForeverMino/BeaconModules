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

QColor Theme::shadowInk() const
{
    return m_isDarkMode ? QColor(QStringLiteral("#08090A")) : QColor(QStringLiteral("#262422"));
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

QColor Theme::success() const
{
    return m_isDarkMode ? QColor(QStringLiteral("#6E9552")) : QColor(QStringLiteral("#5F8245"));
}

QColor Theme::warning() const
{
    return m_isDarkMode ? QColor(QStringLiteral("#DE973B")) : QColor(QStringLiteral("#D4882A"));
}

QColor Theme::danger() const
{
    return m_isDarkMode ? QColor(QStringLiteral("#E07A62")) : QColor(QStringLiteral("#D96B52"));
}

QColor Theme::info() const
{
    return m_isDarkMode ? QColor(QStringLiteral("#5485A6")) : QColor(QStringLiteral("#3E6B89"));
}

QColor Theme::plum() const
{
    return m_isDarkMode ? QColor(QStringLiteral("#9174BD")) : QColor(QStringLiteral("#7B5EA7"));
}

QColor Theme::slate() const
{
    return m_isDarkMode ? QColor(QStringLiteral("#73848E")) : QColor(QStringLiteral("#5C6B73"));
}

QColor Theme::successText() const
{
    return m_isDarkMode ? QColor(QStringLiteral("#8CC068")) : QColor(QStringLiteral("#466631"));
}

QColor Theme::warningText() const
{
    return m_isDarkMode ? QColor(QStringLiteral("#F0B35B")) : QColor(QStringLiteral("#A66617"));
}

QColor Theme::dangerText() const
{
    return m_isDarkMode ? QColor(QStringLiteral("#F08E77")) : QColor(QStringLiteral("#B84A34"));
}

QColor Theme::infoText() const
{
    return m_isDarkMode ? QColor(QStringLiteral("#7DB0D1")) : QColor(QStringLiteral("#2E5570"));
}

} // namespace Beacon::Core
