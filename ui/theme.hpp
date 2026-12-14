#pragma once

#include <QColor>
#include <QString>
#include <array>

class QComboBox;
class QIcon;
class QPainter;
class QRect;

namespace vocum {

enum class Theme { Dark, RetroTerminal, Aero, Vapourwave };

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
void applyTheme(Theme theme);
void paintThemeBackdrop(QPainter &painter, const QRect &bounds, Theme theme);

}
