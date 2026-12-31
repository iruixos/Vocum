#include "theme.hpp"
#include "aero.hpp"
#include "art.hpp"

#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QGraphicsDropShadowEffect>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <cmath>
#include <QFontDatabase>
#include <QIcon>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QSettings>
#include <QStandardPaths>
#include <QStyledItemDelegate>
#include <QStyle>
#include <QStyleHints>
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
#include <QAccessibilityHints>
#endif
#include <QSvgRenderer>

namespace vocum {
namespace {

// Saved IDs are independent of names and positions in the gallery.
// clang-format off
ThemeSpec themes[] = {
    {Theme::Dark, "dark", "iruixos Dark",
     {"#f9f3f8", "#c2b4bf", "#ffb37d", "#d9cfd9", "#cbbfca", "#392f39", "#843451",
      {"#a087a2", "#cfb9cf", "#f5e7f4"}, {"#f437a4", "#fb577e", "#ff9b4b"},
      {"#f527a5", "#fb4a79", "#ff923e"}, {"#141116", "#21121c", "#331c26"}},
     "#171319", "#211b23", "#302730", "#514150", "#433642", "#ff9ccb", "#64334d", "#ffb78b"},
    {Theme::Skyline, "skyline", "Skyline",
     {"#060c1c", "#354d68", "#0048cb", "#354d68", "#003db5", "#d1e3f3", "#940306",
      {"#486887", "#354d68", "#060c1c"}, {"#0048cb", "#0048cb", "#003db5"},
      {"#e41003", "#dc0c02", "#d90802"}, {"#ffffff", "#eaf5ff", "#b2cce4"}},
     "#f7fbff", "#ffffff", "#eaf5ff", "#b2cce4", "#b2cce4", "#0048cb", "#dbeaff", "#940306"},
    {Theme::Developer, "the-developer", "The Developer",
     {"#f4f6f9", "#a7b0be", "#ffc53d", "#a7b0be", "#f4f6f9", "#3a4250", "#0c0e12",
      {"#a7b0be", "#a7b0be", "#a7b0be"}, {"#ffc53d", "#ffc53d", "#ffc53d"},
      {"#ffc53d", "#ffc53d", "#ffc53d"}, {"#222731", "#222731", "#222731"}},
     "#15181d", "#222731", "#2b313d", "#0c0e12", "#3a4250", "#ffc53d", "#ffc53d", "#ff7a2f"},
    {Theme::RetroTerminal, "retro-terminal", "Retro Terminal",
     {"#befbd3", "#80b896", "#b0ffd1", "#92e9b2", "#80b896", "#234b35", "#009146",
      {"#57856a", "#92b69e", "#d1eedc"}, {"#00c86d", "#00e882", "#8af9b5"},
      {"#00c86d", "#00e882", "#8af9b5"}, {"#01150e", "#03251b", "#084631"}},
     "#011a0f", "#06271a", "#103a28", "#57856a", "#234b35", "#00e882", "#264f37", "#ffdeb2"},
    {Theme::Aero, "aero", "Aero",
     {"#082336", "#204361", "#004c87", "#143952", "#073960", "#bfd6e5", "#0078ac",
      {"#4372a2", "#3e96c4", "#235a91"}, {"#006399", "#008871", "#64af20"},
      {"#44d8ff", "#84fff9", "#c9ff57"}, {"#063663", "#127390", "#028b70"}},
     "#f6fbff", "#ffffff", "#e3f2ff", "#82a8bf", "#aecfe1", "#005d93", "#bde7fc", "#963608"},
    {Theme::Vapourwave, "vapourwave", "Vapourwave",
     {"#faf4ff", "#bfb2db", "#56eee8", "#ddd2f5", "#bfb2db", "#44345f", "#8357bb",
      {"#82729f", "#bfb2db", "#eee7ff"}, {"#ff71d8", "#b398ff", "#56eee8"},
      {"#ff71d8", "#b398ff", "#56eee8"}, {"#120c27", "#351749", "#1a3656"}},
     "#160f2c", "#251941", "#362553", "#82729f", "#44345f", "#ff9ce3", "#523575", "#ffd39f"},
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
    {Theme::Celestial, "celestial", "Celestial",
     {"#f5f3ff", "#c3c4dc", "#cfbeff", "#ebe9fd", "#d8d4fa", "#343951", "#84649a",
      {"#a0a5bd", "#cbcde1", "#f5f3ff"}, {"#e8c580", "#d0b6c0", "#b5a6ff"},
      {"#e8c580", "#d0b6c0", "#b5a6ff"}, {"#090d20", "#121731", "#201a3b"}},
     "#090d20", "#151b33", "#1b223e", "#717898", "#3d4363", "#e8c580", "#372e55", "#ffb083"},
    {Theme::Singularity, "singularity", "Singularity",
     {"#f0f2ff", "#bdc2d9", "#75eaff", "#e5e9fb", "#d4dafa", "#303446", "#3d629b",
      {"#959db8", "#c7cee0", "#eef1ff"}, {"#ab83ff", "#76b3ff", "#48e5ff"},
      {"#ab83ff", "#76b3ff", "#48e5ff"}, {"#070810", "#121125", "#0c1e2a"}},
     "#070810", "#121522", "#191d31", "#6c7599", "#343a54", "#bc9aff", "#29325a", "#ffb98b"},
    {Theme::Reference, "reference", "Reference",
     {"#faf6ed", "#d6cfc3", "#ffdda0", "#eeeae3", "#efdfc8", "#504f4c", "#8a6334",
      {"#aba8a3", "#d5d1cc", "#faf6ed"}, {"#f8ce87", "#fce0a8", "#fff1c9"},
      {"#f8ce87", "#fce0a8", "#fff1c9"}, {"#222221", "#343432", "#262624"}},
     "#222221", "#343432", "#393937", "#8c8982", "#575550", "#f8ce87", "#52432f", "#ffb794"},
    {Theme::Mastering, "mastering", "Mastering",
     {"#f0f6ff", "#c2cfdf", "#9ad5ff", "#dce8f8", "#d2e2f4", "#394959", "#327b78",
      {"#9ba7b5", "#c3cdd8", "#eff3f9"}, {"#79e4bc", "#87d7df", "#97caff"},
      {"#79e4bc", "#87d7df", "#97caff"}, {"#151d26", "#1b2938", "#1a2431"}},
     "#151d26", "#263340", "#293949", "#7c90a7", "#3e5163", "#79e4bc", "#30495c", "#ffb68b"},
    {Theme::Spectrum, "spectrum", "Spectrum",
     {"#f9f6fa", "#aeb4cf", "#8cdcff", "#aeb4cf", "#f9f6fa", "#292c49", "#0c0e1a",
      {"#7ec5e8", "#aeb4cf", "#d5b0ed"}, {"#1c9ad7", "#fa419f", "#ff853e"},
      {"#1c9ad7", "#fa419f", "#ff853e"}, {"#0c0e1a", "#1a1c30", "#292344"}},
     "#10111d", "#1a1c30", "#292c49", "#353954", "#353954", "#d5b0ed", "#292344", "#f6c877"},
};
// clang-format on
Appearance active;

ThemeSpec &findTheme(Theme id) {
    for (auto &theme : themes)
        if (theme.id == id) return theme;
    return themes[0];
}

double luminance(const QColor &c) {
    const auto linear = [](double v) { return v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4); };
    return .2126 * linear(c.redF()) + .7152 * linear(c.greenF()) + .0722 * linear(c.blueF());
}

void setHighlight(const QColor &fill) {
    auto &dev = findTheme(Theme::Developer);
    Q_ASSERT(dev.developer());
    // Match LinkWatch Trace. Preserve the exact chosen fill, including dark
    // custom colours. Text and fine chart lines get a separately legible tint.
    auto tint = fill;
    for (int i = 1; i <= 100 && luminance(tint) < .32; ++i) {
        const auto channel = [i](int v) { return qRound(v + (255 - v) * i / 100.); };
        tint = QColor(channel(fill.red()), channel(fill.green()), channel(fill.blue()));
    }
    dev.selection = fill;
    dev.hotInk = dev.colors.focus = tint;
    dev.colors.brand.fill(fill);
    dev.colors.filteredMeter.fill(tint);
    dev.colors.cubeInside = contrastInk(fill);
}

QString styleSheet(const ThemeSpec &s) {
    const auto &c = s.colors;
    const bool dev = s.developer(), light = s.id == Theme::Skyline;
    QString css = QStringLiteral(R"(
        QWidget { color: @ink; }
        QLabel, QCheckBox, QRadioButton, QSlider, QScrollArea { background: transparent; }
        QDialog, QWidget#settingsPage { background: @page; }
        QFrame#navigation { background: @navigation; border-right: @rule solid @line; }
        QFrame#footer { background: @page; border-top: @rule solid @line; }
        QFrame#card { background: @surface; border: @panel solid @line; border-radius: @large; }
        QFrame#rule { background: @soft; border: 0px; }
        QLabel#muted, QLabel#status, QLabel#description, QLabel#vocumMeaning { color: @muted; }
        QLabel#percentage { color: @focus; font-weight: bold; }
        QLabel#voiceWarning, QLabel#boostWarning { color: @warning; font-weight: bold; }
        QLabel#audioIssue { color: @warning; }
        QLabel#section { font-weight: bold; }
        QCheckBox, QRadioButton { spacing: 9px; padding: 3px 0; }
        QCheckBox:disabled, QRadioButton:disabled { color: @muted; }
        QCheckBox::indicator, QRadioButton::indicator {
            width: 16px; height: 16px; border-radius: @checkRadius; border: 2px solid @muted; background: @surface;
        }
        QRadioButton::indicator { border-radius: 10px; }
        QCheckBox::indicator:checked, QRadioButton::indicator:checked {
            background: @accent; border-color: @hot; image: url(:/vocum/@tick);
        }
        QCheckBox::indicator:hover, QRadioButton::indicator:hover, QCheckBox::indicator:focus,
        QRadioButton::indicator:focus { border-color: @focus; }
        QCheckBox::indicator:disabled, QRadioButton::indicator:disabled { border-color: @line; }
        QCheckBox::indicator:disabled:checked, QRadioButton::indicator:disabled:checked { background: @muted; }
        QComboBox, QPushButton, QLineEdit {
            background: @raised; border: @control solid @line; padding: 8px 13px; border-radius: @radius;
        }
        QComboBox { padding-right: 29px; }
        QComboBox::drop-down { border: none; width: 30px; }
        QComboBox::down-arrow { image: url(:/vocum/chevron.svg); width: 11px; height: 7px; }
        QComboBox QAbstractItemView, QMenu {
            color: @ink; background: @surface; border: @control solid @line;
            selection-color: @selectedInk; selection-background-color: @selected;
        }
        QPushButton:hover, QComboBox:hover { background: @hover; border-color: @hot; }
        QPushButton:focus, QComboBox:focus, QLineEdit:focus { border-color: @focus; }
        QPushButton:disabled, QComboBox:disabled { color: @muted; background: @surface; border-color: @soft; }
        QPushButton#primary, QPushButton#installUpdate, QPushButton#saveSettings, QPushButton#applyColour {
            color: @buttonInk; font-weight: 700; border: @control solid @buttonEdge; background: @fill;
        }
        QPushButton#primary:hover, QPushButton#installUpdate:hover, QPushButton#saveSettings:hover, QPushButton#applyColour:hover,
        QPushButton#primary:focus, QPushButton#installUpdate:focus, QPushButton#saveSettings:focus, QPushButton#applyColour:focus {
            border-color: @ink;
        }
        QPushButton#primary:disabled, QPushButton#installUpdate:disabled, QPushButton#applyColour:disabled {
            color: @muted; background: @raised; border-color: @soft;
        }
        QPushButton[flatTool="true"] {
            padding: 1px; border: 1px solid transparent; background: transparent; border-radius: @radius;
        }
        QPushButton[flatTool="true"]:hover { background: @raised; border-color: @line; }
        QPushButton[flatTool="true"]:focus { border-color: @focus; }
        QPushButton#openWiktionary { color: @hot; text-decoration: underline; padding: 3px 5px; }
        QPushButton[nav="true"] {
            background: transparent; border: @rule solid transparent; padding: 10px; text-align: left;
        }
        QPushButton[nav="true"]:hover { background: @raised; }
        QPushButton[nav="true"]:checked { background: @selected; color: @selectedInk; }
        QPushButton[nav="true"]:focus { border-color: @focus; }
        QSlider { min-height: 19px; }
        QSlider::groove:horizontal { background: @soft; height: 6px; border-radius: @track; }
        QSlider::sub-page:horizontal { background: @fill; border-radius: @track; }
        QSlider::handle:horizontal { background: @ink; border: 2px solid @page; width: 15px; margin: -7px 0; border-radius: @thumb; }
        QSlider::handle:horizontal:focus { border: 2px solid @focus; }
        QProgressBar { border: none; background: @soft; border-radius: @track; }
        QProgressBar::chunk { background: @fill; border-radius: @track; }
        QMenu::item { padding: 6px 16px; }
        QMenu::item:selected { background: @selected; color: @selectedInk; }
        QMenu::item:disabled { color: @muted; }
        QToolTip { color: @ink; background: @surface; border: 1px solid @line; padding: 4px; }
        QScrollBar:vertical { width: 10px; background: @page; }
        QScrollBar::handle:vertical { min-height: 30px; background: @line; border-radius: @track; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
    )");
    if (s.instrument())
        css += QStringLiteral(R"(
        QPushButton:pressed { border-color: @hot; background: @page; }
        QPushButton#primary:pressed, QPushButton#installUpdate:pressed, QPushButton#saveSettings:pressed { background: @focus; color: @buttonInk; }
        QPushButton#primary:focus, QPushButton#installUpdate:focus, QPushButton#saveSettings:focus { border: 2px solid @ink; }
        QPushButton#saveSettings:disabled { background: @surface; color: @muted; border-color: @soft; }
        QSlider::groove:horizontal { background: @line; }
        QSlider::handle:horizontal { background: @accent; }
        QSlider::handle:horizontal:focus { background: @page; border-color: @focus; }
        QPushButton[nav="true"]:checked { border-color: @hot; }
    )");
    if (dev)
        css += QStringLiteral(R"(
        QPushButton[nav="true"]:checked { border-color: @line; }
        QPushButton[nav="true"]:focus { border-color: @ink; }
        QScrollBar::handle:vertical { background: @muted; }
        QRadioButton::indicator { border-radius: 0; }
        QSlider::sub-page:horizontal { background: @hot; }
        QSlider::handle:horizontal { border-color: @line; }
    )");
    if (light)
        css += QStringLiteral(R"(
        QComboBox::down-arrow { image: url(:/vocum/chevron-blue.svg); }
        QFrame#navigation { border-right: 2px solid #dc0c02; }
        QPushButton[nav="true"]:checked { border-left: 3px solid #dc0c02; }
    )");
    if (s.id == Theme::Aero)
        css += QStringLiteral(R"(
        QDialog#vocumSettings, QDialog#vocumAttributions, QDialog#updateConfirmation,
        QFrame#navigation, QFrame#footer { background: transparent; }
        QWidget#settingsPage { background: qlineargradient(x1:0,y1:0,x2:0,y2:1,
            stop:0 #e3f4ff, stop:.18 #ffffff, stop:1 #f7fcff); }
        QFrame#navigation { border: none; }
        QFrame#navigation QLabel, QFrame#navigation QPushButton[nav="true"] { color: #ffffff; }
        QFrame#navigation QPushButton[nav="true"]:hover { background: #176e99; border-color: #d6f5ff; }
        QFrame#navigation QPushButton[nav="true"]:checked {
            color: #092b46; border-color: #5088aa;
            background: qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #ffffff,stop:.48 #e7f9ff,
                stop:.5 #bee6ff,stop:1 #e5f8ff);
        }
        QFrame#navigation QPushButton[nav="true"]:focus { border-color: #ffcf51; }
        QFrame#card { border-color: #adc8db; }
        QLabel#section { color: #064e7a; }
        QComboBox::down-arrow { image: url(:/vocum/chevron-blue.svg); }
        QPushButton, QComboBox {
            border-color: #7795a8;
            background: qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #ffffff,stop:.48 #f6fbfe,
                stop:.5 #d8e8f4,stop:1 #ecf6fc);
        }
        QPushButton:hover, QComboBox:hover {
            border-color: #1684b9;
            background: qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #f0fcff,stop:.49 #d7f6ff,
                stop:.5 #a1d8f0,stop:1 #c1eeff);
        }
        QPushButton:pressed { background: #abd9f1; }
        QPushButton#primary, QPushButton#installUpdate, QPushButton#saveSettings {
            border-color: #003e65;
            background: qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #96d9f2,stop:.05 #3288b4,
                stop:.48 #17678f,stop:.5 #004973,stop:.92 #00638b,stop:1 #28a6bc);
        }
        QPushButton#primary:hover, QPushButton#installUpdate:hover, QPushButton#saveSettings:hover {
            background: qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #bfedfe,stop:.1 #198bb4,
                stop:.48 #096e97,stop:.5 #03537a,stop:.9 #0077a1,stop:1 #56daeb);
        }
        QPushButton#primary:pressed, QPushButton#installUpdate:pressed, QPushButton#saveSettings:pressed { background: #024668; }
        QPushButton#primary:focus, QPushButton#installUpdate:focus, QPushButton#saveSettings:focus { border: 2px solid #edab29; }
        QSlider::groove:horizontal { background: #c8deee; border: 1px solid #5984a2; }
        QSlider::sub-page:horizontal { background: #086d9d; }
        QSlider::handle:horizontal {
            background: qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 #a3d5ee,stop:.45 #ffffff,
                stop:1 #85c0dd); border: 1px solid #1e5983; border-radius: 4px;
        }
        QSlider::handle:horizontal:focus { border: 2px solid #004680; }
    )");
    const auto &stops = c.filteredMeter;
    const auto gradient = QStringLiteral("qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 %1,stop:.5 %2,stop:1 %3)")
                              .arg(stops[0].name(), stops[1].name(), stops[2].name());
    const auto px = [](int n) { return QString::number(n) + "px"; };
    const bool spectrum = s.id == Theme::Spectrum;
    const auto accent = spectrum ? QColor(spectrumAccent(active.spectrum).fill) : dev ? s.selection : s.hotInk;
    const auto selected = light ? QColor("#003db5") : s.selection;
    css.replace("@selectedInk", dev || light ? contrastInk(selected).name() : c.ink.name())
        .replace("@selected", selected.name())
        .replace("@buttonInk", s.buttonInk().name())
        .replace("@buttonEdge", spectrum ? accent.name() : dev ? s.line.name() : stops[1].name())
        .replace("@tick", contrastInk(accent) == Qt::white ? "checkmark-light.svg" : "checkmark.svg")
        .replace("@navigation", spectrum ? "#0c0e1a" : s.surface.name())
        .replace("@fill", spectrum ? accent.name()
                          : dev     ? s.selection.name()
                          : light ? stops[0].name()
                                  : gradient)
        .replace("@hover", dev ? s.softLine.name() : s.selection.name())
        .replace("@accent", accent.name())
        .replace("@ink", c.ink.name())
        .replace("@muted", c.muted.name())
        .replace("@page", s.page.name())
        .replace("@surface", s.surface.name())
        .replace("@raised", s.raised.name())
        .replace("@line", s.line.name())
        .replace("@soft", s.softLine.name())
        .replace("@warning", s.warning.name())
        .replace("@focus", c.focus.name())
        .replace("@hot", s.hotInk.name())
        .replace("@checkRadius", px(s.radius(4)))
        .replace("@large", px(s.radius(11)))
        .replace("@radius", px(s.radius()))
        .replace("@track", px(s.radius(3)))
        .replace("@thumb", px(s.radius(9)))
        .replace("@control", px(dev ? 3 : 1))
        .replace("@panel", px(dev ? 4 : 1))
        .replace("@rule", px(dev ? 2 : 1));
    return css;
}

// A popup can inherit a dark desktop's highlight after Qt has applied our
// palette. Paint the Aero row and its text as one unit, including keyboard focus.
class ChoiceDelegate final : public QStyledItemDelegate {
  public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p, const QStyleOptionViewItem &item, const QModelIndex &index) const override {
        const auto &s = currentStyle();
        if (s.id != Theme::Aero) return QStyledItemDelegate::paint(p, item, index);
        QStyleOptionViewItem option(item);
        initStyleOption(&option, index);
        const auto bounds = option.rect;
        p->save();
        p->setClipRect(bounds, Qt::IntersectClip);
        p->fillRect(bounds, s.surface);
        if (option.state & QStyle::State_Selected) {
            QLinearGradient light(bounds.topLeft(), bounds.bottomLeft());
            light.setColorAt(0, QColor("#edfaff"));
            light.setColorAt(.5, QColor("#cceeff"));
            light.setColorAt(1, QColor("#b6e1fc"));
            p->setBrush(light);
            p->setPen(QColor("#5899c2"));
            p->drawRoundedRect(bounds.adjusted(0, 0, -1, -1), 2, 2);
        }
        p->setFont(option.font);
        p->setPen(option.state & QStyle::State_Enabled ? s.colors.ink : s.colors.muted);
        auto text = bounds.adjusted(8, 0, -8, 0);
        if (!option.icon.isNull()) {
            option.icon.paint(p, QRect(text.left(), text.center().y() - 8, 16, 16));
            text.adjust(22, 0, 0, 0);
        }
        p->drawText(text, Qt::AlignLeading | Qt::AlignVCenter | Qt::TextSingleLine,
                    option.fontMetrics.elidedText(option.text, Qt::ElideRight, text.width()));
        p->restore();
    }
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        auto size = QStyledItemDelegate::sizeHint(option, index);
        if (currentStyle().id == Theme::Aero) size += QSize(12, 8);
        return size;
    }
};

class BlockShadow final : public QGraphicsDropShadowEffect {
  public:
    BlockShadow(QWidget *owner, bool panel) : QGraphicsDropShadowEffect(owner) {
        setColor(QColor("#0c0e12"));
        setBlurRadius(0);
        setOffset(panel ? 6 : 3);
        if (!panel) owner->installEventFilter(this);
    }

  protected:
    bool eventFilter(QObject *object, QEvent *event) override {
        if (event->type() == QEvent::Enter || event->type() == QEvent::Leave)
            setOffset(event->type() == QEvent::Enter ? 6 : 3);
        return QGraphicsDropShadowEffect::eventFilter(object, event);
    }
};
} // namespace

void styleChoices(QComboBox *combo) { combo->setItemDelegate(new ChoiceDelegate(combo)); }

void applyBlocks(QWidget *root) {
    for (auto *widget : root->findChildren<QWidget *>()) {
        if (widget->property("axiBlock").toBool()) {
            if (!currentStyle().developer()) {
                widget->setGraphicsEffect(nullptr);
                widget->setProperty("axiBlock", false);
            }
            continue;
        }
        if (!currentStyle().developer() || widget->graphicsEffect() || widget->property("flatTool").toBool() ||
            widget->property("nav").toBool() || widget->property("painted").toBool())
            continue;
        const bool panel = widget->objectName() == "card";
        if (panel || qobject_cast<QPushButton *>(widget) || qobject_cast<QComboBox *>(widget) ||
            qobject_cast<QLineEdit *>(widget)) {
            widget->setGraphicsEffect(new BlockShadow(widget, panel));
            widget->setProperty("axiBlock", true);
        }
    }
}

QColor parseHighlight(const QString &text) {
    static const QRegularExpression hex(QStringLiteral("\\A#[0-9a-fA-F]{6}\\z"));
    return hex.match(text).hasMatch() ? QColor(text) : QColor();
}

QColor contrastInk(const QColor &fill) {
    static const QColor ink("#0c0e12");
    const auto level = luminance(fill) + .05;
    if (level / (luminance(ink) + .05) >= 4.5) return ink;
    return 1.05 / level >= 4.5 ? Qt::white : Qt::black;
}

const SpectrumAccent &spectrumAccent(const QString &name) {
    for (const auto &accent : spectrumAccents)
        if (name == QLatin1String(accent.name)) return accent;
    return spectrumAccents[1]; // Purple
}

QLinearGradient spectrumGradient(QPointF start, QPointF end) {
    QLinearGradient gradient(start, end);
    for (size_t i = 0; i < std::size(spectrumAccents); ++i)
        gradient.setColorAt(i / double(std::size(spectrumAccents) - 1), spectrumAccents[i].fill);
    return gradient;
}

QColor ThemeSpec::buttonInk() const {
    if (id == Theme::Spectrum) return QColor("#0a0b16");
    return developer() ? colors.cubeInside : contrastInk(colors.filteredMeter.front());
}

QColor ThemeSpec::good() const {
    if (id == Theme::Spectrum) return QColor("#94dbac");
    if (id == Theme::Aero) return QColor("#00432a");
    return QColor(id == Theme::Skyline ? "#006334" : developer() ? "#2fd38a" : "#75e6ab");
}

int ThemeSpec::radius(int normal) const {
    if (developer() || id == Theme::RetroTerminal || id == Theme::Synthesizer) return 0;
    if (id == Theme::Aero || id == Theme::Mastering || id == Theme::Singularity) return qMin(4, normal);
    return id == Theme::Skyline ? 2 : normal;
}

std::span<const ThemeSpec> themeList() {
    return themes;
}

const ThemeSpec &themeSpec(Theme theme) {
    return findTheme(theme);
}

const ThemeSpec &currentStyle() {
    return themeSpec(active.theme);
}
Theme themeFromSlug(const QString &slug) {
    for (const auto &spec : themes)
        if (slug == QLatin1String(spec.slug)) return spec.id;
    return Theme::Dark;
}
QString themeSlug(Theme theme) {
    return QString::fromLatin1(themeSpec(theme).slug);
}
const ThemeColors &themeColors(Theme theme) {
    return themeSpec(theme).colors;
}

void applyTheme(const Appearance &look) {
    static const QFont desktop = QApplication::font();
    static bool initial = true;
    const bool restyle = initial || active.theme != look.theme || active.highlight != look.highlight ||
                         active.spectrum != look.spectrum;
    active = look;
    if (!restyle) return;
    initial = false;
    setHighlight(look.highlight);
    auto &spectrum = findTheme(Theme::Spectrum);
    spectrum.hotInk = spectrum.colors.meterValue = spectrumAccent(look.spectrum).link;
    const auto &s = currentStyle();
    QFont font = desktop;
    if (font.pointSizeF() > 0 && font.pointSizeF() < 10.5) font.setPointSizeF(10.5);
    if (s.id == Theme::RetroTerminal || s.id == Theme::Synthesizer) {
        font.setFamilies(
            {"IBM Plex Mono", "Liberation Mono", QFontDatabase::systemFont(QFontDatabase::FixedFont).family()});
        font.setStyleHint(QFont::Monospace);
    } else if (s.id == Theme::Aero) {
        font.setFamilies({"Segoe UI", "Tahoma", desktop.family()});
    } else if (s.id == Theme::NorthernLights) {
        font.setFamilies({"Lato", "Noto Sans", desktop.family()});
    } else if (s.developer()) {
        font.setFamilies({"Inter", "Adwaita Sans", desktop.family()});
    }
    QApplication::setFont(font);
    QPalette p = QApplication::style()->standardPalette();
    p.setColor(QPalette::Window, s.page);
    p.setColor(QPalette::Base, s.surface);
    p.setColor(QPalette::AlternateBase, s.raised);
    p.setColor(QPalette::Button, s.raised);
    for (auto role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText, QPalette::ToolTipText})
        p.setColor(role, s.colors.ink);
    p.setColor(QPalette::Highlight, s.selection);
    p.setColor(QPalette::HighlightedText, s.developer() ? s.buttonInk() : s.colors.ink);
    if (s.id == Theme::Spectrum) {
        p.setColor(QPalette::Highlight, spectrumAccent(look.spectrum).fill);
        p.setColor(QPalette::HighlightedText, s.buttonInk());
        p.setColor(QPalette::Link, s.hotInk);
    }
    p.setColor(QPalette::ToolTipBase, s.surface);
    p.setColor(QPalette::Disabled, QPalette::Text, s.colors.muted);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, s.colors.muted);
    QApplication::setPalette(p);
    qApp->setStyleSheet(styleSheet(s));
}

QIcon trayIcon(Theme theme, const QIcon &defaultIcon) {
    if (theme == Theme::Dark) return defaultIcon;

    // The original themes use a tinted launcher silhouette. Instrument
    // themes share the same ribbon as the panel and the update dialogs.
    const auto &spec = themeSpec(theme);
    QSvgRenderer logo(QStringLiteral(":/vocum/vocum.svg"));
    const QString mark = QStringLiteral("mark");
    if (!logo.elementExists(mark)) return defaultIcon;
    const auto &colors = themeColors(theme);
    QLinearGradient ink(18, 52, 106, 43);
    ink.setColorAt(0, colors.brand[0]);
    ink.setColorAt(.5, colors.brand[1]);
    ink.setColorAt(1, colors.brand[2]);
    if (theme == Theme::Spectrum) ink = spectrumGradient({18, 52}, {106, 43});
    QLinearGradient fill(0, 128, 128, 0);
    fill.setColorAt(0, colors.header.front());
    fill.setColorAt(1, colors.header.back());
    const bool angular = theme == Theme::RetroTerminal || theme == Theme::Synthesizer ||
                         theme == Theme::Developer || theme == Theme::Skyline;
    const qreal radius = angular ? 0 : 29;
    QIcon icon;
    for (int size : {16, 22, 24, 32, 48, 64, 128, 256}) {
        QPixmap tile(size, size);
        tile.fill(Qt::transparent);
        QPainter p(&tile);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(size / 128., size / 128.);
        if (spec.instrument()) {
            p.save();
            p.resetTransform();
            const qreal inset = size < 32 ? 0. : .055 * size;
            paintMark(p, QRectF(inset, .18 * size, size - 2 * inset, .64 * size), spec);
            p.restore();
            // At tray sizes the deep indigo folds merge into the dark tile.
            // Lift just the ribbon with the theme's violet-to-cyan gradient.
            if (theme == Theme::Singularity) {
                p.save();
                p.setCompositionMode(QPainter::CompositionMode_SourceAtop);
                p.setOpacity(size < 48 ? .44 : .25);
                p.fillRect(logo.viewBox(), ink);
                p.restore();
            }
        } else {
            logo.render(&p, mark, logo.boundsOnElement(mark));
            p.setCompositionMode(QPainter::CompositionMode_SourceIn);
            p.fillRect(logo.viewBox(), theme == Theme::Developer ? QBrush(colors.cubeInside) : QBrush(ink));
        }
        p.setCompositionMode(QPainter::CompositionMode_DestinationOver);
        p.setBrush(theme == Theme::Developer ? QBrush(colors.brand[0]) : QBrush(fill));
        p.setPen(QPen(colors.brand.front().darker(180), 2));
        p.drawRoundedRect(QRectF(2, 2, 124, 124), radius, radius);
        p.end();
        icon.addPixmap(tile);
    }
    return icon;
}

bool allowsMotion(const QWidget &widget) {
    if (active.reduceMotion) return false;
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
    if (QApplication::styleHints()->accessibility()->motionPreference() == Qt::MotionPreference::ReducedMotion)
        return false;
#endif
    if (!widget.style()->styleHint(QStyle::SH_Widget_Animate, nullptr, &widget)) return false;
    const auto path = QStandardPaths::locate(QStandardPaths::GenericConfigLocation, "kdeglobals");
    return path.isEmpty() ||
           QSettings(path, QSettings::IniFormat).value("KDE/AnimationDurationFactor", 1.).toDouble() > 0.;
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
        paintAeroSky(p, bounds);
    } else if (themeSpec(theme).instrument()) {
        const auto &s = themeSpec(theme);
        QLinearGradient finish(bounds.topLeft(), bounds.bottomLeft());
        auto tint = s.colors.header.back();
        tint.setAlpha(88);
        finish.setColorAt(0, tint);
        finish.setColorAt(.56, Qt::transparent);
        p.fillRect(bounds, finish);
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
    } else if (theme == Theme::NorthernLights) {
        const auto &stops = themeColors(theme).brand;
        QRadialGradient light(bounds.bottomRight(), bounds.height() * .78);
        QColor tint = stops[1];
        tint.setAlpha(26);
        light.setColorAt(0, tint);
        light.setColorAt(1, Qt::transparent);
        p.fillRect(bounds, light);
    }
}

} // namespace vocum
