#include "theme.hpp"

#include <QApplication>
#include <QComboBox>
#include <QFontDatabase>
#include <QIcon>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QStyle>
#include <QSvgRenderer>

namespace vocum {
namespace {

// The coloured themes use the iruixos site's page, control and cube palettes.
struct ThemeSpec {
    Theme id;
    const char *slug;  // Persistent settings ID. Keep stable across renames and reordering.
    const char *name;
    ThemeColors colors;
    QColor page, surface, raised, line, softLine, hotInk, selection, warning;
};

const ThemeSpec themes[] = {
    {Theme::Dark, "dark", "Dark",
     {"#f9f3f8", "#c2b4bf", "#ffb37d", "#d9cfd9", "#cbbfca", "#392f39", "#843451",
      {"#a087a2", "#cfb9cf", "#f5e7f4"}, {"#f437a4", "#fb577e", "#ff9b4b"},
      {"#f527a5", "#fb4a79", "#ff923e"}, {"#141116", "#21121c", "#331c26"}},
     "#171319", "#211b23", "#302730", "#514150", "#433642", "#ff9ccb", "#64334d", "#ffb78b"},
    {Theme::RetroTerminal, "retro-terminal", "Retro Terminal",
     {"#befbd3", "#80b896", "#b0ffd1", "#92e9b2", "#80b896", "#234b35", "#009146",
      {"#57856a", "#92b69e", "#d1eedc"}, {"#00c86d", "#00e882", "#8af9b5"},
      {"#00c86d", "#00e882", "#8af9b5"}, {"#01150e", "#03251b", "#084631"}},
     "#011a0f", "#06271a", "#103a28", "#57856a", "#234b35", "#00e882", "#264f37", "#ffdeb2"},
    {Theme::Aero, "aero", "Aero",
     {"#f6fcff", "#c9e0eb", "#ffefac", "#e2f3fb", "#c9e0eb", "#315b71", "#3585a9",
      {"#7399af", "#b4d4e5", "#eefaff"}, {"#79dbff", "#8be4dc", "#bff195"},
      {"#79dbff", "#8be4dc", "#bff195"}, {"#092e49", "#12587e", "#207d89"}},
     "#10364e", "#1a435a", "#285a73", "#7399af", "#50788c", "#abedff", "#24658c", "#ffe6a6"},
    {Theme::Vapourwave, "vapourwave", "Vapourwave",
     {"#faf4ff", "#bfb2db", "#56eee8", "#ddd2f5", "#bfb2db", "#44345f", "#8357bb",
      {"#82729f", "#bfb2db", "#eee7ff"}, {"#ff71d8", "#b398ff", "#56eee8"},
      {"#ff71d8", "#b398ff", "#56eee8"}, {"#120c27", "#351749", "#1a3656"}},
     "#160f2c", "#251941", "#362553", "#82729f", "#44345f", "#ff9ce3", "#523575", "#ffd39f"},
};

const ThemeSpec &specFor(Theme theme) {
    for (const auto &spec : themes)
        if (spec.id == theme) return spec;
    return themes[0];
}

QString styleSheet(const ThemeSpec &spec) {
    QString css = QStringLiteral(R"(
        QWidget { color: @ink; }
        QLabel, QCheckBox, QSlider { background: transparent; }
        QCheckBox { spacing: 8px; padding: 3px 0; }
        QCheckBox:disabled { color: @muted; }
        QCheckBox::indicator { width: 17px; height: 17px; border-radius: 4px; border: 2px solid @muted; background: @surface; }
        QCheckBox::indicator:checked { background: @hot; border-color: @hot; image: url(:/vocum/checkmark.svg); }
        QCheckBox::indicator:hover, QCheckBox::indicator:focus { border-color: @focus; }
        QCheckBox::indicator:disabled { background: @raised; border-color: @line; }
        QCheckBox::indicator:disabled:checked { background: @muted; }
        QLabel#subtitle, QLabel#muted, QLabel#status { color: @muted; }
        QLabel#field { font-weight: 600; }
        QLabel#percentage { color: @end; font-weight: 600; }
        QLabel#badge { color: @muted; background: @surface; border: 1px solid @line; padding: 4px 11px; border-radius: 10px; }
        QLabel#badge[active="true"] { color: @hot; background: @raised; border-color: @hot; }
        QLabel#status[issue="true"] { color: @warning; }
        QFrame#rule { background: @soft; }
        QFrame#card { background: @surface; border: 1px solid @line; border-radius: 10px; }
        QComboBox, QPushButton { background: @raised; border: 1px solid @line; padding: 7px 13px; border-radius: 5px; }
        QComboBox { padding-right: 24px; }
        QComboBox QAbstractItemView, QMenu {
            color: @ink; background: @surface; border: 1px solid @line;
            selection-color: @ink; selection-background-color: @selection;
        }
        QPushButton:hover, QComboBox:hover { background: @selection; }
        QPushButton:focus, QComboBox:focus { border-color: @focus; }
        QPushButton:disabled, QComboBox:disabled { color: @muted; background: @surface; border-color: @soft; }
        QPushButton#primary {
            color: @page; font-weight: 700; padding: 10px 16px; border: 1px solid @mid; background: @gradient;
        }
        QPushButton#primary:hover { border-color: @focus; background: @hoverGradient; }
        QPushButton#primary:focus { border: 2px solid @focus; padding: 9px 15px; }
        QPushButton#primary:disabled { color: @muted; background: @raised; border-color: @soft; }
        QSlider { min-height: 20px; }
        QSlider::groove:horizontal { background: @soft; height: 5px; border-radius: 2px; }
        QSlider::sub-page:horizontal { background: @gradient; border-radius: 2px; }
        QSlider::handle:horizontal { background: @ink; border: 1px solid @line; width: 15px; margin: -6px 0; border-radius: 8px; }
        QSlider:focus::handle:horizontal { border: 2px solid @focus; }
        QMenu::item { padding: 5px 16px; }
        QMenu::item:selected { background: @selection; }
        QToolTip { color: @ink; background: @surface; border: 1px solid @line; padding: 3px; }
    )");
    switch (spec.id) {
    case Theme::Dark:
        // Keep the original Vocum palette for existing installations.
        css += QStringLiteral(R"(
            QCheckBox:disabled, QPushButton:disabled, QComboBox:disabled { color:#a491a0; }
            QCheckBox::indicator { border-color:#c4afbf; }
            QCheckBox::indicator:checked { background:#ff87a3; border-color:#ff87a3; }
            QCheckBox::indicator:hover, QCheckBox::indicator:focus { border-color:#ffb37d; }
            QCheckBox::indicator:disabled { background:#302830; border-color:#776875; }
            QCheckBox::indicator:disabled:checked { background:#ad8493; }
            QLabel#percentage { color:#ffa66f; }
            QLabel#badge { color:#ddc7d6; background:#2a222b; border-color:#4c3b49; }
            QLabel#badge[active="true"] { color:#ff9ccb; background:#422036; border-color:#834464; }
            QFrame#card { border-color:#423542; }
            QPushButton:hover, QComboBox:hover { background:#3c2d3a; }
            QPushButton:focus, QComboBox:focus { border-color:#ff9c63; }
            QPushButton:disabled, QComboBox:disabled { background:#29232a; border-color:#3c303a; }
            QPushButton#primary { color:#1a1219; border-color:#fe7888; }
            QPushButton#primary:focus { border-color:#ffd3b7; }
            QPushButton#primary:disabled { color:#b3a0af; background:#3d2b39; border-color:#4a3544; }
            QSlider::groove:horizontal { background:#40323f; }
            QSlider::handle:horizontal { background:#f9eeef; border-color:#b3809e; }
            QSlider:focus::handle:horizontal { border-color:#ffaf7d; }
            QMenu { background:#29212a; border-color:#554354; }
            QMenu::item:selected { background:#61344d; }
        )");
        break;
    case Theme::RetroTerminal:
        css += QStringLiteral(R"(
            QFrame#card, QPushButton, QComboBox, QLabel#badge, QCheckBox::indicator,
            QSlider::handle:horizontal, QSlider::groove:horizontal, QSlider::sub-page:horizontal { border-radius: 0; }
            QPushButton#primary { background: @hot; border-color: @hot; }
            QPushButton#primary:hover { background: @end; }
            QPushButton#primary:disabled { background:@raised; border-color:@soft; }
            QComboBox QAbstractItemView { selection-color: @page; selection-background-color: @hot; }
        )");
        break;
    case Theme::Aero:
        // The site places pale glossy input controls on a deep blue-green desktop.
        css += QStringLiteral(R"(
            QFrame#card { border: 1px solid #a3cbda; border-radius: 7px;
                background: qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #f4faff,stop:1 #d9ecf6); }
            QFrame#card QLabel, QFrame#card QCheckBox { color: #163448; }
            QFrame#card QLabel#muted { color: #3c5a6c; }
            QFrame#card QLabel#percentage { color: #07577d; }
            QFrame#card QFrame#rule { background: #afc9d7; }
            QCheckBox::indicator { background: #fcfeff; border-color: #52778e; }
            QCheckBox::indicator:checked { background: #8be4dc; border-color: #376b77; }
            QCheckBox::indicator:hover, QCheckBox::indicator:focus { border-color: #06476e; }
            QCheckBox::indicator:disabled { background:#d9e6ed; border-color:#869eab; }
            QCheckBox::indicator:disabled:checked { background:#b3cbd3; }
            QFrame#card QCheckBox:disabled { color:#596f7c; }
            QPushButton, QComboBox { color: #102f44; border-color: #648396; border-radius: 4px;
                background: qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #fcfeff,stop:.48 #e2eef6,stop:.5 #bfd7e6,stop:1 #e3f2fa); }
            QPushButton:hover, QComboBox:hover { border-color:#2482af; background:#d6edfa; }
            QPushButton:focus, QComboBox:focus { border: 2px solid #06476e; padding: 6px 12px; }
            QPushButton:disabled, QComboBox:disabled { color:#596d79; border-color:#a1b6c2; background:#dce6ec; }
            QComboBox QAbstractItemView { color:#163448; background:#f4faff; selection-color:white; selection-background-color:#24658c; }
            QPushButton#primary { color:#20361b; border-color:#55794e;
                background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #f0fbdc,stop:.48 #c8e8a8,stop:.5 #a3d37e,stop:1 #d5f2b6); }
            QPushButton#primary:hover { background:#dbf3c3; border-color:#76a355; }
            QPushButton#primary:focus { border-color:#ffefac; }
            QPushButton#primary:disabled { color:#59704f; background:#bbcdb2; border-color:#7d9672; }
            QSlider::groove:horizontal { background:#b0c9d7; }
            QSlider::sub-page:horizontal { background:qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 #3375a3,stop:1 #228880); }
            QSlider::handle:horizontal { background:#f4faff; border-color:#406b83; }
            QSlider:focus::handle:horizontal { border-color:#06476e; }
        )");
        break;
    case Theme::Vapourwave:
        css += QStringLiteral(R"(
            QFrame#card { border-color: #82729f;
                background:qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 #302048,stop:.55 #251941,stop:1 #22213f); }
        )");
        break;
    }

    QString gradient = QStringLiteral("qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 %1,stop:.5 %2,stop:1 %3)");
    const auto &accents = spec.colors.brand;
    QString fill = gradient.arg(accents[0].name(), accents[1].name(), accents[2].name());
    QString hover = gradient.arg(accents[0].lighter(115).name(), accents[1].lighter(115).name(), accents[2].lighter(115).name());
    if (spec.id == Theme::Dark) {
        fill = gradient.arg("#f641a8", "#fb597f", "#ff9e51");
        hover = QStringLiteral("qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 #ff71bd,stop:1 #ffb77a)");
    }
    return css.replace("@gradient", fill).replace("@hoverGradient", hover)
        .replace("@page", spec.page.name()).replace("@surface", spec.surface.name())
        .replace("@raised", spec.raised.name()).replace("@line", spec.line.name()).replace("@soft", spec.softLine.name())
        .replace("@hot", spec.hotInk.name()).replace("@selection", spec.selection.name()).replace("@warning", spec.warning.name())
        .replace("@ink", spec.colors.ink.name()).replace("@muted", spec.colors.muted.name()).replace("@focus", spec.colors.focus.name())
        .replace("@mid", accents[1].name()).replace("@end", accents[2].name());
}

} // namespace

Theme themeFromSlug(const QString &slug) {
    for (const auto &spec : themes)
        if (slug == QLatin1String(spec.slug)) return spec.id;
    return Theme::Dark;
}

QString themeSlug(Theme theme) { return QString::fromLatin1(specFor(theme).slug); }
const ThemeColors &themeColors(Theme theme) { return specFor(theme).colors; }

void populateThemeSelector(QComboBox &selector, Theme current) {
    for (const auto &spec : themes)
        selector.addItem(QString::fromLatin1(spec.name), QString::fromLatin1(spec.slug));
    selector.setCurrentIndex(selector.findData(themeSlug(current)));
}

QIcon trayIcon(Theme theme, const QIcon &defaultIcon) {
    if (theme == Theme::Dark) return defaultIcon;

    // The launcher's simple vector silhouette stays legible even on a 16 px tray.
    QSvgRenderer logo(QStringLiteral(":/vocum/vocum.svg"));
    const QString mark = QStringLiteral("mark");
    if (!logo.elementExists(mark)) return defaultIcon;
    const auto &colors = themeColors(theme);
    QLinearGradient ink(18, 52, 106, 43);
    ink.setColorAt(0, colors.brand[0]);
    ink.setColorAt(.5, colors.brand[1]);
    ink.setColorAt(1, colors.brand[2]);
    QLinearGradient fill(0, 128, 128, 0);
    fill.setColorAt(0, colors.header.front());
    fill.setColorAt(1, colors.header.back());
    const qreal radius = theme == Theme::RetroTerminal ? 10 : 29;
    QIcon icon;
    for (int size : {16, 22, 24, 32, 48, 64, 128, 256}) {
        QPixmap tile(size, size);
        tile.fill(Qt::transparent);
        QPainter p(&tile);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(size / 128., size / 128.);
        logo.render(&p, mark, logo.boundsOnElement(mark));
        p.setCompositionMode(QPainter::CompositionMode_SourceIn);
        p.fillRect(logo.viewBox(), ink);
        p.setCompositionMode(QPainter::CompositionMode_DestinationOver);
        p.setBrush(fill);
        p.setPen(QPen(colors.brand.front().darker(180), 2));
        p.drawRoundedRect(QRectF(2, 2, 124, 124), radius, radius);
        p.end();
        icon.addPixmap(tile);
    }
    return icon;
}

void applyTheme(Theme theme) {
    const auto &spec = specFor(theme);
    // Start from the original desktop font each time so switching away from
    // Retro Terminal restores the user's font size and family.
    static const QFont desktopFont = QApplication::font();
    QFont font = desktopFont;
    if (theme == Theme::RetroTerminal) {
        font.setFamilies({"IBM Plex Mono", "Cascadia Mono", "Consolas", "Liberation Mono",
                          QFontDatabase::systemFont(QFontDatabase::FixedFont).family()});
        font.setStyleHint(QFont::Monospace);
    } else if (theme == Theme::Aero) {
        font.setFamilies({"Segoe UI", "Tahoma", desktopFont.family()});
    }
    QApplication::setFont(font);
    QPalette palette = QApplication::style()->standardPalette();
    palette.setColor(QPalette::Window, spec.page);
    palette.setColor(QPalette::Base, spec.surface);
    palette.setColor(QPalette::AlternateBase, spec.raised);
    palette.setColor(QPalette::Button, spec.raised);
    palette.setColor(QPalette::Text, spec.colors.ink);
    palette.setColor(QPalette::WindowText, spec.colors.ink);
    palette.setColor(QPalette::ButtonText, theme == Theme::Aero ? QColor("#102f44") : spec.colors.ink);
    palette.setColor(QPalette::Highlight, spec.selection);
    palette.setColor(QPalette::HighlightedText, spec.colors.ink);
    palette.setColor(QPalette::ToolTipBase, spec.surface);
    palette.setColor(QPalette::ToolTipText, spec.colors.ink);
    palette.setColor(QPalette::Disabled, QPalette::Text, spec.colors.muted);
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, spec.colors.muted);
    QApplication::setPalette(palette);
    qApp->setStyleSheet(styleSheet(spec));
}

void paintThemeBackdrop(QPainter &p, const QRect &bounds, Theme theme) {
    if (theme == Theme::RetroTerminal) {
        static const QPixmap scanlines = [] {
            QPixmap tile(1, 4);
            tile.fill(Qt::transparent);
            QPainter line(&tile);
            line.fillRect(0, 3, 1, 1, QColor(87, 255, 157, 10));
            return tile;
        }();
        p.drawTiledPixmap(bounds, scanlines);
    } else if (theme == Theme::Aero) {
        QLinearGradient sky(bounds.topLeft(), bounds.bottomRight());
        sky.setColorAt(0, QColor("#315f80"));
        sky.setColorAt(.39, QColor("#183d55"));
        sky.setColorAt(.7, QColor("#235b62"));
        sky.setColorAt(1, QColor("#10364e"));
        p.fillRect(bounds, sky);
        // The site's aurora has a pair of translucent bands at the top right.
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        QRectF ellipse(-bounds.width()*.3, -bounds.height()*.87, bounds.width()*1.8, bounds.height()*1.27);
        p.setPen(QPen(QColor(143, 240, 217, 22), 8));
        p.drawEllipse(ellipse);
        p.setPen(QPen(QColor(124, 219, 245, 24), 3));
        p.drawEllipse(ellipse.adjusted(-13, -13, 13, 13));
        p.restore();
    } else if (theme == Theme::Vapourwave) {
        const int horizon = bounds.top() + bounds.height() * .63;
        const int bottom = bounds.bottom();
        QLinearGradient fade(0, horizon, 0, bottom);
        fade.setColorAt(0, Qt::transparent);
        fade.setColorAt(.58, QColor(173, 125, 241, 42));
        fade.setColorAt(1, QColor(86, 238, 232, 12));
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QBrush(fade), 1));
        for (int row = horizon + 10; row <= bottom; row += 22)
            p.drawLine(bounds.left(), row, bounds.right(), row);
        const int center = bounds.center().x();
        for (int x = bounds.left() - bounds.width(); x <= bounds.right() + bounds.width(); x += 88)
            p.drawLine(QPointF(center + (x - center) * .35, horizon), QPointF(x, bottom));
        p.restore();
    }
}

}
