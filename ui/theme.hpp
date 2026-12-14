#pragma once

#include <QColor>
#include <QString>
#include <array>

class QComboBox;
class QIcon;
class QPainter;
class QRect;
class QWidget;

namespace vocum {

enum class Theme {
    Dark, RetroTerminal, Aero, Vapourwave, Studio1978, Sakura, Obsidian, Synthesizer, NorthernLights, DeepSpace
};

struct ThemeColors {
    QColor ink, muted, focus;
    QColor meterLabel, meterValue, meterEmpty, cubeInside;
    std::array<QColor, 3> inputMeter, filteredMeter, brand, header;
};

Theme themeFromSlug(const QString &slug);
QString themeSlug(Theme theme);
void populateThemeSelector(QComboBox &selector, Theme current);
const ThemeColors &themeColors(Theme theme);
QIcon trayIcon(Theme theme, const QIcon &defaultIcon);
bool hasHeaderScene(Theme theme);
bool allowsMotion(const QWidget &widget);
void applyTheme(Theme theme);
void paintThemeBackdrop(QPainter &painter, const QRect &bounds, Theme theme);

}
