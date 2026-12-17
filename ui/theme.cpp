#include "theme.hpp"

#include <QApplication>
#include <QComboBox>
#include <QFontDatabase>
#include <QIcon>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QSettings>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleHints>
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
#include <QAccessibilityHints>
#endif
#include <QSvgRenderer>

namespace vocum {
namespace {

// Keep the saved ID independent of the display name and position in this table.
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
    {Theme::Studio1978, "studio-1978", "Studio 1978",
     {"#fff1d6", "#d8c2aa", "#ffcf7c", "#f5dcbd", "#ffcb78", "#574233", "#964724",
      {"#cf9861", "#ffe7aa", "#ff9c50"}, {"#ff9534", "#ffca52", "#ff6542"},
      {"#ff9c52", "#ffce7f", "#ffedbf"}, {"#271713", "#59301d", "#341d15"}},
     "#251c17", "#332822", "#47392e", "#997957", "#65503e", "#ffd28a", "#78431e", "#ffa189"},
    {Theme::Sakura, "sakura", "Sakura",
     {"#402039", "#73465a", "#8d1052", "#61314a", "#78224d", "#eacfd8", "#f396b1",
      {"#986980", "#763f66", "#633351"}, {"#c94075", "#a82262", "#72234e"},
      {"#99244d", "#b52c68", "#77294e"}, {"#fff5ef", "#ffdfeb", "#f4bbc9"}},
     "#fff2f4", "#fffcfa", "#ffecf0", "#ce94a7", "#e5bdcb", "#a31852", "#ffd4de", "#a82b18"},
    {Theme::Obsidian, "obsidian", "Obsidian",
     {"#faf7f9", "#c2b9c0", "#ffadb3", "#eee7eb", "#ffc5ca", "#38343b", "#a42543",
      {"#99929e", "#cec5d2", "#ffffff"}, {"#fe304d", "#ff667a", "#ffc0bc"},
      {"#ff425e", "#ff6874", "#ff9582"}, {"#0c0b10", "#221319", "#120e15"}},
     "#0d0d11", "#19191f", "#28272d", "#66545f", "#40363e", "#ff8695", "#622236", "#ffbf88"},
    {Theme::Synthesizer, "synthesizer", "Synthesizer",
     {"#fff8e9", "#c4c7cb", "#fff58b", "#e0e2dd", "#ffcf63", "#404248", "#ab5137",
      {"#28c6b7", "#80efc5", "#ffe967"}, {"#ffdb53", "#ff8648", "#ff474e"},
      {"#ff7145", "#ffd650", "#53ead2"}, {"#17171e", "#262330", "#14252a"}},
     "#1a1b21", "#282931", "#363740", "#81818a", "#4d4e58", "#58edd7", "#105c57", "#ffb196"},
    {Theme::NorthernLights, "northern-lights", "Northern Lights",
     {"#effffa", "#b1d4d1", "#c4ffda", "#bcecdf", "#adedd9", "#254650", "#497978",
      {"#8f94ee", "#b9b3ff", "#ffe2fc"}, {"#53deac", "#73ffdc", "#62c4ff"},
      {"#54f399", "#67ebde", "#bea6ff"}, {"#08162c", "#083842", "#20305a"}},
     "#071b27", "#0c2935", "#143c47", "#518387", "#305a63", "#70ffcb", "#22544f", "#ffcc91"},
    {Theme::DeepSpace, "deep-space", "Deep Space",
     {"#f4f6ff", "#b5c0e6", "#c6efff", "#cbd8fa", "#a6dfff", "#233259", "#315ea0",
      {"#8496da", "#c0c9ff", "#ecf5ff"}, {"#6f70ff", "#49bbff", "#cbffff"},
      {"#8999ff", "#6ac6ff", "#ceefff"}, {"#080d22", "#191d53", "#102856"}},
     "#080f23", "#111c38", "#1b2a50", "#5874b1", "#314367", "#87dfff", "#31498a", "#ffbf92"},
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
        QProgressBar { border: none; background: @soft; border-radius: 3px; }
        QProgressBar::chunk { background: @gradient; border-radius: 3px; }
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
    case Theme::Studio1978:
        css += QStringLiteral(R"(
            QFrame#card { border-radius: 5px; border-color: #ac8560;
                background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #42332a,stop:.5 #332822,stop:1 #2a211d); }
            QComboBox, QPushButton, QLabel#badge, QCheckBox::indicator { border-radius: 3px; }
            QLabel#badge[active="true"] { color:#2a190f; background:#ffcb71; border-color:#fee4b5; }
            QSlider::groove:horizontal { background:#140f0d; height:6px; }
            QSlider::handle:horizontal { width:12px; border-radius:2px; border-color:#201510;
                background:qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 #a38c74,stop:.4 #fff5d4,stop:.6 #ffefd6,stop:1 #b1977d); }
            QPushButton#primary { border-radius:4px; border-color:#f7deaa;
                background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #ffe3a9,stop:.52 #efb561,stop:1 #d79040); }
        )");
        break;
    case Theme::Sakura:
        css += QStringLiteral(R"(
            QFrame#card { border-radius:16px; border-color:#d89eb2; }
            QComboBox, QPushButton { border-radius:11px; }
            QPushButton#primary { color:white; border-radius:18px; }
            QPushButton#primary:hover { background:#841747; }
            QSlider::handle:horizontal { background:#fff7f8; border:2px solid @hot; }
            QCheckBox::indicator:checked { background:#f9adc5; border-color:@hot; }
            QCheckBox::indicator:disabled:checked { background:#d0bcc8; }
            QLabel#badge[active="true"] { background:#ffe2e8; color:#862043; border-color:#c67290; }
        )");
        break;
    case Theme::Obsidian:
        css += QStringLiteral(R"(
            QFrame#card { border-radius:4px; border-top:2px solid #ad3148;
                background:qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 #232228,stop:.62 #16151c,stop:1 #25151e); }
            QComboBox, QPushButton, QLabel#badge, QCheckBox::indicator { border-radius:2px; }
            QLabel#badge[active="true"] { color:#ffa5af; background:#421421; border-color:#ce2c4a; }
            QSlider::handle:horizontal { border-radius:1px; width:7px; background:#ff929d; }
            QPushButton#primary { border-color:#ff657b;
                background:qlineargradient(x1:0,y1:0,x2:1,y2:.1,stop:0 #fb4762,stop:.56 #ff7581,stop:1 #ff4b55); }
        )");
        break;
    case Theme::Synthesizer:
        css += QStringLiteral(R"(
            QFrame#card { border-radius:5px; border-top:3px solid #ff7944; }
            QComboBox, QPushButton, QCheckBox::indicator, QLabel#badge { border-radius:3px; }
            QLabel#badge[active="true"] { background:#10282b; border-color:#40cbbd; }
            QLabel#percentage { color:#ffd650; }
            QSlider::groove:horizontal, QSlider::sub-page:horizontal { height:4px; border-radius:0; }
            QSlider::handle:horizontal { width:12px; border-radius:1px; margin:-8px 0; border-color:#17161b;
                background:qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 #ef7035,stop:.4 #ff8551,stop:.41 #fff9cf,stop:.59 #fff9cf,stop:.6 #ff8551,stop:1 #eb632e); }
            QPushButton#primary { background:#ffcb4b; border-color:#ffe67e; }
            QPushButton#primary:hover { background:#ffdf76; }
        )");
        break;
    case Theme::NorthernLights:
        css += QStringLiteral(R"(
            QFrame#card { border-radius:14px;
                background:qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 #10353a,stop:.57 #102b3b,stop:1 #1d2341); }
            QComboBox, QPushButton { border-radius:9px; }
            QPushButton#primary { border-radius:17px; }
            QLabel#badge[active="true"] { background:#0b4139; border-color:#51bc94; }
        )");
        break;
    case Theme::DeepSpace:
        css += QStringLiteral(R"(
            QFrame#card { border-radius:9px;
                background:qlineargradient(x1:0,y1:1,x2:1,y2:0,stop:0 #0c1833,stop:1 #1a2450); }
            QComboBox, QPushButton { border-radius:6px; }
            QLabel#badge[active="true"] { color:#b2e7ff; background:#16336a; border-color:#6193de; }
            QSlider::handle:horizontal { background:#ddf9ff; border:2px solid #519bfa; }
        )");
        break;
    }

    if (hasHeaderScene(spec.id)) {
        css += QStringLiteral(R"(
            QComboBox::drop-down { border:none; width:26px; }
            QComboBox::down-arrow { image:url(:/vocum/%1); width:10px; height:7px; }
        )").arg(spec.id == Theme::Sakura ? "chevron-plum.svg" : "chevron.svg");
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
    const bool angular = theme == Theme::RetroTerminal || theme == Theme::Synthesizer || theme == Theme::Obsidian;
    const qreal radius = angular ? 10 : 29;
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

bool hasHeaderScene(Theme theme) {
    return theme == Theme::Studio1978 || theme == Theme::Sakura || theme == Theme::Obsidian ||
           theme == Theme::Synthesizer || theme == Theme::NorthernLights || theme == Theme::DeepSpace;
}

bool allowsMotion(const QWidget &widget) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
    if (QApplication::styleHints()->accessibility()->motionPreference() == Qt::MotionPreference::ReducedMotion)
        return false;
#endif
    if (!widget.style()->styleHint(QStyle::SH_Widget_Animate, nullptr, &widget)) return false;
    const auto path = QStandardPaths::locate(QStandardPaths::GenericConfigLocation, "kdeglobals");
    return path.isEmpty() || QSettings(path, QSettings::IniFormat).value("KDE/AnimationDurationFactor", 1.).toDouble() > 0.;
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
    } else if (theme == Theme::Studio1978) {
        font.setFamilies({"Fira Sans", "Liberation Sans", desktopFont.family()});
    } else if (theme == Theme::Sakura) {
        font.setFamilies({"Cantarell", "Noto Sans", desktopFont.family()});
    } else if (theme == Theme::Obsidian) {
        font.setFamilies({"Inter", "Adwaita Sans", desktopFont.family()});
    } else if (theme == Theme::Synthesizer) {
        font.setFamilies({"IBM Plex Mono", "Adwaita Mono", "Liberation Mono", desktopFont.family()});
    } else if (theme == Theme::NorthernLights) {
        font.setFamilies({"Lato", "Noto Sans", desktopFont.family()});
    } else if (theme == Theme::DeepSpace) {
        font.setFamilies({"Space Grotesk", "Fira Sans", desktopFont.family()});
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
    if (bounds.isEmpty()) return;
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
    } else if (theme == Theme::Studio1978) {
        // Brushed metal grain, tinted to match the walnut header.
        for (int y = 0; y < bounds.height(); y+=2)
            p.fillRect(0,y,bounds.width(),1,QColor(255,208,151,4+(y*73)%9));
    } else if (theme == Theme::DeepSpace) {
        p.save();
        p.setPen(Qt::NoPen);
        for (int i=0; i<bounds.width()*bounds.height()/2900; ++i) {
            p.setBrush(QColor(157,204,255,35+(i*13)%44));
            p.drawEllipse(QPointF((i*31+i*i)%bounds.width(), (i*113)%bounds.height()), .8, .8);
        }
        p.restore();
    } else if (theme == Theme::NorthernLights || theme == Theme::Sakura || theme == Theme::Obsidian) {
        const auto &stops = themeColors(theme).brand;
        QRadialGradient light(bounds.bottomRight(), bounds.height()*.78);
        QColor tint = stops[1];
        tint.setAlpha(theme == Theme::Obsidian ? 18 : 26);
        light.setColorAt(0, tint);
        light.setColorAt(1, Qt::transparent);
        p.fillRect(bounds, light);
    }
}

}
