#pragma once

#include <QColor>
#include <QString>
#include <array>
#include <span>

class QIcon;
class QLinearGradient;
class QPointF;
class QComboBox;
class QPainter;
class QRect;
class QWidget;

namespace vocum {

enum class Theme {
    Dark, Skyline, Developer, RetroTerminal, Aero, Vapourwave, Synthesizer, NorthernLights,
    Celestial, Singularity, Reference, Mastering, Spectrum
};

struct ThemeColors {
    QColor ink, muted, focus;
    QColor meterLabel, meterValue, meterEmpty, cubeInside;
    std::array<QColor, 3> inputMeter, filteredMeter, brand, header;
};

struct ThemeSpec {
    Theme id;
    const char *slug;
    const char *name;
    ThemeColors colors;
    QColor page, surface, raised, line, softLine, hotInk, selection, warning;
    bool developer() const { return id == Theme::Developer; }
    bool instrument() const {
        return id == Theme::Celestial || id == Theme::Singularity ||
               id == Theme::Reference || id == Theme::Mastering;
    }
    QColor buttonInk() const;
    QColor good() const;
    int radius(int normal = 7) const;
};

struct Highlight {
    const char *name, *hex;
};
inline constexpr Highlight highlights[] = {
    {"Axi Gold", "#ffc53d"},      {"Electric Blue", "#3b82f6"}, {"Refined Cyan", "#5eadd5"},
    {"Amber Warm", "#f59e0b"},    {"Emerald Mint", "#34d399"},  {"Rose Pink", "#f43f5e"},
    {"Violet Purple", "#8b5cf6"}, {"Crimson Red", "#ef4444"},   {"Slate Silver", "#94a3b8"},
    {"Teal Ocean", "#14b8a6"},    {"Gold Bronze", "#d4a017"},   {"Electric Cyan", "#22d3ee"},
    {"Sakura Pink", "#ffb7c5"},   {"Magenta", "#f527a5"},       {"Forest Green", "#228b22"},
    {"Garnet Red", "#9b1b30"}};

// Selection and link colours from the same five iruixos Plasma schemes as Verity.
struct SpectrumAccent {
    const char *name, *fill, *link;
};
inline constexpr SpectrumAccent spectrumAccents[] = {
    {"Blue", "#1c9ad7", "#7ec5e8"}, {"Purple", "#b674df", "#d5b0ed"},
    {"Pink", "#fa419f", "#fc93c8"}, {"Coral", "#ff6479", "#ffa7b3"},
    {"Tangerine", "#ff853e", "#ffb991"}};
const SpectrumAccent &spectrumAccent(const QString &name);
QLinearGradient spectrumGradient(QPointF start, QPointF end);

struct Appearance {
    Theme theme = Theme::Dark;
    QColor highlight{highlights[0].hex};
    QString spectrum = "Purple";
    bool dock = false, compact = false, continuous = false, reduceMotion = false;
    bool operator==(const Appearance &) const = default;
};

std::span<const ThemeSpec> themeList();
Theme themeFromSlug(const QString &slug);
QString themeSlug(Theme theme);
const ThemeSpec &themeSpec(Theme theme);
const ThemeSpec &currentStyle();
const ThemeColors &themeColors(Theme theme);
QColor parseHighlight(const QString &text);
QColor contrastInk(const QColor &fill);
QIcon trayIcon(Theme theme, const QIcon &defaultIcon);
bool allowsMotion(const QWidget &widget);
void applyTheme(const Appearance &look);
void styleChoices(QComboBox *combo);
void applyBlocks(QWidget *root);
void paintThemeBackdrop(QPainter &painter, const QRect &bounds, Theme theme);

} // namespace vocum
