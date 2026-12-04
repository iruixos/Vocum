#pragma once

#include <QColor>
#include <QString>
#include <array>

class QPainter;
class QRect;

namespace vocum {

enum class Theme { Dark, RetroTerminal, Aero, Vapourwave };

struct ThemeColors {
    QColor ink, muted, focus;
    QColor meterLabel, meterValue, meterEmpty, cubeInside;
    std::array<QColor, 3> inputMeter, filteredMeter, brand;
};

Theme themeFromSlug(const QString &slug);
QString themeSlug(Theme theme);
QString themeName(Theme theme);
const ThemeColors &themeColors(Theme theme);
void applyTheme(Theme theme);
void paintThemeBackdrop(QPainter &painter, const QRect &bounds, Theme theme);

}
