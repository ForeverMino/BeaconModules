#pragma once

#include <QColor>
#include <QString>
#include <QVector>

namespace Beacon::Core
{

struct Palette
{
    QString name;
    QColor accent;
    QColor subtle;
};

inline const QVector<Palette>& getAvailablePalettes()
{
    static const QVector<Palette> palettes = {{QStringLiteral("Teal"),
                                               QColor(QStringLiteral("#2E8B82")),
                                               QColor(QStringLiteral("#D9EDE9"))},
                                              {QStringLiteral("Terracotta"),
                                               QColor(QStringLiteral("#D96B52")),
                                               QColor(QStringLiteral("#F9E2DD"))},
                                              {QStringLiteral("Ochre"),
                                               QColor(QStringLiteral("#D49B42")),
                                               QColor(QStringLiteral("#F7ECDA"))},
                                              {QStringLiteral("Sage"),
                                               QColor(QStringLiteral("#6B8E23")),
                                               QColor(QStringLiteral("#E8EEDC"))},
                                              {QStringLiteral("Olive"),
                                               QColor(QStringLiteral("#708238")),
                                               QColor(QStringLiteral("#E7EBD8"))},
                                              {QStringLiteral("Denim"),
                                               QColor(QStringLiteral("#3E6B89")),
                                               QColor(QStringLiteral("#D9E6EE"))},
                                              {QStringLiteral("Indigo"),
                                               QColor(QStringLiteral("#4B0082")),
                                               QColor(QStringLiteral("#DED0ED"))},
                                              {QStringLiteral("Clay"),
                                               QColor(QStringLiteral("#B66A50")),
                                               QColor(QStringLiteral("#F1DFD8"))},
                                              {QStringLiteral("Rust"),
                                               QColor(QStringLiteral("#B7410E")),
                                               QColor(QStringLiteral("#F4D8CD"))},
                                              {QStringLiteral("Burgundy"),
                                               QColor(QStringLiteral("#800020")),
                                               QColor(QStringLiteral("#E8CCD3"))},
                                              {QStringLiteral("Crimson"),
                                               QColor(QStringLiteral("#9E2A2B")),
                                               QColor(QStringLiteral("#F0D4D4"))},
                                              {QStringLiteral("Plum"),
                                               QColor(QStringLiteral("#704264")),
                                               QColor(QStringLiteral("#E6D7E3"))},
                                              {QStringLiteral("Copper"),
                                               QColor(QStringLiteral("#CB6D51")),
                                               QColor(QStringLiteral("#F7DFD8"))},
                                              {QStringLiteral("Sandstone"),
                                               QColor(QStringLiteral("#C29B78")),
                                               QColor(QStringLiteral("#F4ECE4"))},
                                              {QStringLiteral("Forest"),
                                               QColor(QStringLiteral("#2C5E43")),
                                               QColor(QStringLiteral("#D5E4DB"))},
                                              {QStringLiteral("Moss"),
                                               QColor(QStringLiteral("#4A5D4E")),
                                               QColor(QStringLiteral("#DCE2DD"))},
                                              {QStringLiteral("Slate"),
                                               QColor(QStringLiteral("#5C6B73")),
                                               QColor(QStringLiteral("#DEE2E5"))},
                                              {QStringLiteral("Steel"),
                                               QColor(QStringLiteral("#4682B4")),
                                               QColor(QStringLiteral("#D9E5F0"))},
                                              {QStringLiteral("Charcoal"),
                                               QColor(QStringLiteral("#333333")),
                                               QColor(QStringLiteral("#D6D6D6"))},
                                              {QStringLiteral("Espresso"),
                                               QColor(QStringLiteral("#4B382A")),
                                               QColor(QStringLiteral("#DDD7D2"))}};
    return palettes;
}

} // namespace Beacon::Core