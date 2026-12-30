#pragma once

#include <QColor>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

namespace Beacon::Core
{

// Central Paper & Ink theme singleton exposed to QML (persists dark mode & accent palette).
class Theme : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // Theme State
    Q_PROPERTY(bool isDarkMode READ isDarkMode WRITE setDarkMode NOTIFY darkModeChanged)
    Q_PROPERTY(QString activePalette READ activePalette WRITE setActivePalette NOTIFY paletteChanged)
    Q_PROPERTY(QVariantList availablePalettes READ availablePalettes CONSTANT)

    // Surface & Ink Colors
    Q_PROPERTY(QColor background READ background NOTIFY colorsChanged)
    Q_PROPERTY(QColor surface READ surface NOTIFY colorsChanged)
    Q_PROPERTY(QColor surfaceAlt READ surfaceAlt NOTIFY colorsChanged)
    Q_PROPERTY(QColor border READ border NOTIFY colorsChanged)
    Q_PROPERTY(QColor shadow READ shadow NOTIFY colorsChanged)
    Q_PROPERTY(QColor shadowInk READ shadowInk NOTIFY colorsChanged)
    Q_PROPERTY(QColor textPrimary READ textPrimary NOTIFY colorsChanged)
    Q_PROPERTY(QColor textSecondary READ textSecondary NOTIFY colorsChanged)
    Q_PROPERTY(QColor accent READ accent NOTIFY colorsChanged)

    // Semantic Accent & Text Colors
    Q_PROPERTY(QColor success READ success NOTIFY colorsChanged)
    Q_PROPERTY(QColor warning READ warning NOTIFY colorsChanged)
    Q_PROPERTY(QColor danger READ danger NOTIFY colorsChanged)
    Q_PROPERTY(QColor info READ info NOTIFY colorsChanged)
    Q_PROPERTY(QColor plum READ plum NOTIFY colorsChanged)
    Q_PROPERTY(QColor slate READ slate NOTIFY colorsChanged)
    Q_PROPERTY(QColor successText READ successText NOTIFY colorsChanged)
    Q_PROPERTY(QColor warningText READ warningText NOTIFY colorsChanged)
    Q_PROPERTY(QColor dangerText READ dangerText NOTIFY colorsChanged)
    Q_PROPERTY(QColor infoText READ infoText NOTIFY colorsChanged)

    // Typography & Layout Metrics
    Q_PROPERTY(QString fontHeading READ fontHeading CONSTANT)
    Q_PROPERTY(QString fontBody READ fontBody CONSTANT)
    Q_PROPERTY(QString fontMono READ fontMono CONSTANT)
    Q_PROPERTY(int borderWidth MEMBER m_borderWidth CONSTANT)
    Q_PROPERTY(int shadowOffset MEMBER m_shadowOffset CONSTANT)
    Q_PROPERTY(int radius MEMBER m_radius CONSTANT)

public:
    explicit Theme(QObject* parent = nullptr);

    bool isDarkMode() const { return m_isDarkMode; }
    void setDarkMode(bool dark);

    QString activePalette() const { return m_activePalette; }
    void setActivePalette(const QString& palette);

    static QVariantList availablePalettes();

    QColor background() const;
    QColor surface() const;
    QColor surfaceAlt() const;
    QColor border() const;
    QColor shadow() const;
    QColor shadowInk() const;
    QColor textPrimary() const;
    QColor textSecondary() const;
    QColor accent() const;

    QColor success() const;
    QColor warning() const;
    QColor danger() const;
    QColor info() const;
    QColor plum() const;
    QColor slate() const;
    QColor successText() const;
    QColor warningText() const;
    QColor dangerText() const;
    QColor infoText() const;

    static QString fontHeading() { return QStringLiteral("Plus Jakarta Sans"); }
    static QString fontBody() { return QStringLiteral("Inter"); }
    static QString fontMono() { return QStringLiteral("JetBrains Mono"); }

signals:
    void darkModeChanged();
    void paletteChanged();
    void colorsChanged();

private:
    void updateCachedAccent();

    bool m_isDarkMode{false};
    QString m_activePalette{QStringLiteral("Teal")};
    QColor m_cachedAccent{0x2E, 0x8B, 0x82};

    const int m_borderWidth{2};
    const int m_shadowOffset{3};
    const int m_radius{6};
};

} // namespace Beacon::Core