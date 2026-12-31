#include "identity.hpp"
#include "preferences.hpp"
#include "art.hpp"
#include "brandcredit.hpp"
#include "panel.hpp"

#include <QAbstractButton>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QTextDocument>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainterPath>
#include <QPushButton>
#include <QProgressBar>
#include <QRadioButton>
#include <QScreen>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QUrl>
#include <algorithm>
#include <cmath>

namespace vocum {
namespace {

struct Section {
    const char *name;
    Glyph icon;
};
constexpr Section sections[] = {{"Appearance", Glyph::Palette}, {"Themes", Glyph::Swatch},
                                {"Microphone", Glyph::Mic},     {"Voice & Filter", Glyph::Waveform},
                                {"Mic check", Glyph::Listen},
                                {"Startup", Glyph::Power},      {"Updates", Glyph::Update},
                                {"Compatibility", Glyph::Check}, {"About", Glyph::Info}};

QLabel *label(const QString &text, const char *name = "muted") {
    auto *l = new QLabel(text);
    l->setTextFormat(Qt::PlainText);
    l->setObjectName(name);
    l->setWordWrap(true);
    l->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    return l;
}

QLabel *heading(const QString &text) {
    auto *l = label(text, "heading");
    QFont font = l->font();
    font.setPixelSize(23);
    font.setWeight(QFont::Bold);
    l->setFont(font);
    return l;
}

QPushButton *action(const QString &text, const QString &id) {
    auto *b = new QPushButton(text);
    b->setObjectName(id);
    b->setCursor(Qt::PointingHandCursor);
    b->setAutoDefault(false);
    return b;
}

QComboBox *combo(const QString &name, const char *id) {
    auto *b = new QComboBox;
    styleChoices(b);
    b->setObjectName(id);
    b->setAccessibleName(name);
    b->setFocusPolicy(Qt::StrongFocus);
    return b;
}

QCheckBox *check(const QString &text, const char *name) {
    auto *c = new QCheckBox(text);
    c->setObjectName(name);
    c->setCursor(Qt::PointingHandCursor);
    return c;
}

QVBoxLayout *card(QVBoxLayout *column) {
    auto *frame = new QFrame;
    frame->setObjectName("card");
    auto *inner = new QVBoxLayout(frame);
    inner->setContentsMargins(16, 14, 16, 14);
    inner->setSpacing(10);
    column->addWidget(frame);
    return inner;
}

QHBoxLayout *row(QVBoxLayout *column) {
    auto *line = new QHBoxLayout;
    line->setSpacing(12);
    column->addLayout(line);
    return line;
}

QSize available(QWidget *parent, QSize preferred) {
    const auto screen = parent->screen()->availableGeometry().size() - QSize(24, 60);
    return preferred.boundedTo(screen);
}

void showAttributions(QWidget *parent) {
    auto *dialog = new AeroDialog(parent);
    dialog->setObjectName("vocumAttributions");
    dialog->setWindowTitle("Attributions · " + appTitle());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    auto *layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(12);
    layout->addWidget(heading("Attributions"));

    auto *scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    auto *content = new QWidget;
    auto *column = new QVBoxLayout(content);
    column->setContentsMargins(0, 0, 8, 8);
    column->setSpacing(12);
    column->setAlignment(Qt::AlignTop);
    const auto &style = currentStyle();
    auto credit = [&](Glyph icon, const QString &title, const QString &text) {
        auto *group = card(column);
        auto *header = row(group);
        auto *mark = new QLabel;
        mark->setPixmap(glyph(icon, style.hotInk).pixmap(QSize(20, 20), parent->devicePixelRatioF()));
        header->addWidget(mark);
        header->addWidget(label(title, "section"), 1);
        auto *description = label({}, "projectCredits");
        description->setTextFormat(Qt::RichText);
        description->setTextInteractionFlags(Qt::TextBrowserInteraction);
        description->setOpenExternalLinks(true);
        description->setText("<style>a { color: " + style.hotInk.name() + "; }</style>" + text);
        group->addWidget(description);
    };
    credit(Glyph::Waveform, "Noise suppression and echo",
           "Cadence uses Giga’s <a href='https://github.com/salute-developers/giga-edge-enhance'>GigaEdge Enhance</a> "
           "quality48 model. Vocum adapts code by <a href='https://github.com/Zazen9/'>Zazen9</a> from "
           "<a href='https://github.com/Zazen9/accordance'>Accordance</a> for Cadence and "
           "<a href='https://github.com/Zazen9/Vocom/commit/bb1937d5b'>Vocom</a> for speaker echo cancellation.");
    credit(Glyph::Palette, "Design and artwork",
           "The Developer theme adapts <a href='https://github.com/darkharasho/axi-design'>Axi design</a> by "
           "<a href='https://github.com/darkharasho/'>darkharasho</a>. The CachyOS project created the logo "
           "on the Compatibility page.");
    credit(Glyph::Mic, "Training and evaluation",
           "Temporal uses speech from the <a href='https://doi.org/10.7488/ds/2645'>VCTK corpus</a> and keyboard "
           "recordings from <a href='https://github.com/spatam/kad'>KAD</a> and "
           "<a href='https://doi.org/10.5281/zenodo.15148876'>Pedro Pinto and colleagues</a>. Testing also used "
           "Yoshiyuki Kobayashi’s <a href='https://zenodo.org/records/16564409'>Keyboard Sound Dataset</a>.");
    credit(Glyph::Layers, "Libraries and packaging",
           "Qt 6, KDE Frameworks and Wayland support the interface. PipeWire routes audio, GStreamer provides "
           "Kiss FFT and NVIDIA CUDA accelerates filtering. The portable builds use AppImage and Debian libraries.");
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    layout->addWidget(scroll, 1);

    auto *footer = row(layout);
    auto *notices = action("Full credits and licences ↗", "openNotices");
    const QUrl url(beta ? "https://github.com/iruixos/Vocum/blob/beta/1.3/THIRD-PARTY.md"
                        : "https://github.com/iruixos/Vocum/blob/main/THIRD-PARTY.md");
    notices->setToolTip(url.toString());
    QObject::connect(notices, &QPushButton::clicked, dialog, [dialog, url] {
        if (!QDesktopServices::openUrl(url)) QMessageBox::information(dialog, "Third-party notices", url.toString());
    });
    footer->addWidget(notices);
    footer->addStretch();
    auto *close = action("Close", "closeAttributions");
    footer->addWidget(close);
    QObject::connect(close, &QPushButton::clicked, dialog, &QDialog::accept);
    applyBlocks(dialog);
    dialog->resize(available(parent, QSize(620, 650)));
    close->setFocus();
    dialog->open();
}

// Use the same artwork as the live window. Each choice remains a native,
// keyboard-focusable button with an accessible checked state.
class Tile final : public QAbstractButton {
  public:
    Tile(const QString &caption, Theme theme, bool layout = false, bool dock = false)
        : theme_(theme), layout_(layout), dock_(dock) {
        setText(!layout && theme == Theme::Dark ? "Dark" : caption);
        setAccessibleName(caption);
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    QSize sizeHint() const override { return {150, (layout_ ? 114 : 71) + qMax(29, fontMetrics().height() + 10)}; }
    QSize minimumSizeHint() const override { return {96, sizeHint().height()}; }

  protected:
    void resizeEvent(QResizeEvent *event) override {
        QAbstractButton::resizeEvent(event);
        if (!split()) return;
        // Two native checkable buttons occupy the first cell. Use complementary
        // masks so both the artwork and the captions are real pointer targets.
        const QRegion left(QPolygon({{0, 0}, topCut(), lowerCut(), {lowerCut().x(), height()}, {0, height()}}));
        setMask(theme_ == Theme::Dark ? left : QRegion(rect()).subtracted(left));
    }
    bool hitButton(const QPoint &point) const override {
        return split() ? mask().contains(point) : QAbstractButton::hitButton(point);
    }
    void keyPressEvent(QKeyEvent *e) override {
        // Qt's directional navigation can't distinguish overlapping centres.
        if (!layout_ && ((theme_ == Theme::Dark && e->key() == Qt::Key_Right) ||
                         (theme_ == Theme::Skyline && e->key() == Qt::Key_Left) ||
                         (theme_ == Theme::Spectrum && e->key() == Qt::Key_Left))) {
            auto *next = group()->button(int(theme_ == Theme::Spectrum ? Theme::Dark : Theme::Spectrum));
            next->setFocus(Qt::TabFocusReason);
            next->click();
        } else if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
            click();
        else
            QAbstractButton::keyPressEvent(e);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto &s = currentStyle();
        const bool dev = s.developer(), selected = isChecked();
        const int inset = dev ? 8 : 2;
        const auto box = QRectF(rect()).adjusted(2, 2, -inset, -inset);
        const auto radius = s.radius(10);
        if (dev) p.fillRect(box.translated(underMouse() ? 6 : 3, underMouse() ? 6 : 3), s.line);
        QPainterPath clip;
        clip.addRoundedRect(box, radius, radius);
        p.save();
        p.setClipPath(clip);
        const auto caption = fontMetrics().boundingRect(
            QRect(0, 0, qMax(1, int(box.width()) - 8), height()), Qt::AlignCenter | Qt::TextWordWrap, text());
        const auto art = box.adjusted(0, 0, 0, -qMax(29, caption.height() + 8));
        p.fillRect(box, s.surface);
        if (layout_)
            paintLayout(p, art, dock_);
        else
            paintGallery(p, art, themeSpec(theme_));
        auto bar = box.adjusted(0, art.height(), 0, 0);
        p.fillRect(bar, selected ? s.selection : s.raised);
        if (split()) {
            if (theme_ == Theme::Spectrum) bar.setLeft(lowerCut().x());
            else bar.setRight(lowerCut().x());
            // Match both labels and keep them on one line on narrow screens.
            auto f = font();
            const auto ratio = qMin((lowerCut().x() - 10.) / fontMetrics().horizontalAdvance("Dark"),
                                    (box.right() - lowerCut().x() - 8.) / fontMetrics().horizontalAdvance("Spectrum"));
            if (ratio < 1.) {
                f.setPixelSize(qMax(9, int(QFontInfo(f).pixelSize() * ratio)));
                p.setFont(f);
            }
        }
        p.setPen(selected && dev ? s.buttonInk() : s.colors.ink);
        p.drawText(bar.adjusted(4, 0, -4, 0), Qt::AlignCenter | Qt::TextWordWrap, text());
        p.restore();
        p.setPen(QPen(hasFocus()     ? s.colors.focus
                      : selected     ? s.hotInk
                      : underMouse() ? s.colors.muted
                                     : s.line,
                      dev ? 3 : (selected || hasFocus() ? 2 : 1)));
        p.setBrush(Qt::NoBrush);
        p.drawPath(clip);
        if (split()) {
            p.setPen(QPen(selected || hasFocus() ? s.hotInk : s.line, selected || hasFocus() ? 3 : 1.5));
            p.setClipPath(clip);
            p.drawLine(topCut(), lowerCut());
            p.drawLine(lowerCut(), {lowerCut().x(), int(box.bottom())});
        }
        if (selected)
            paintCheck(p, split() && theme_ == Theme::Spectrum ? box.topRight() + QPointF(-17, 17)
                                                               : box.topLeft() + QPointF(17, 17));
        if (hasFocus()) {
            p.setPen(QPen(s.colors.ink, 1, Qt::DashLine));
            p.drawRoundedRect(box.adjusted(4, 4, -4, -4), radius, radius);
        }
    }

  private:
    bool split() const { return !layout_ && (theme_ == Theme::Dark || theme_ == Theme::Spectrum); }
    QPoint topCut() const { return {qRound(width() * .65), 0}; }
    QPoint lowerCut() const { return {qRound(width() * .36), 69}; }
    const Theme theme_;
    const bool layout_, dock_;
};

class Sample final : public QWidget {
  public:
    enum Kind { ThemeArt, Meters, AboutArt };
    explicit Sample(Kind kind) : kind_(kind) {
        if (kind == AboutArt)
            setFixedHeight(84);
        else
            setFixedSize(kind == Meters ? QSize(133, 29) : QSize(100, 51));
    }
    bool continuous = false;

  protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (kind_ == Meters) {
            paintMeter(p, QRect(0, 5, width(), 7), false, .88, continuous);
            paintMeter(p, QRect(0, 18, width(), 7), true, .65, continuous);
        } else {
            QPainterPath shape;
            shape.addRoundedRect(rect(), currentStyle().radius(), currentStyle().radius());
            p.setClipPath(shape);
            paintGallery(p, rect(), currentStyle());
        }
    }

  private:
    const Kind kind_;
};

QIcon colourChip(const QColor &color, bool selected) {
    QPixmap pix(48, 48);
    pix.fill(color);
    QPainter p(&pix);
    p.setPen(QPen(contrastInk(color), 3));
    p.drawRect(QRect(1, 1, 46, 46));
    if (selected) {
        p.setPen(QPen(contrastInk(color), 5));
        p.drawPolyline(QPolygonF{{9, 23}, {20, 34}, {39, 15}});
    }
    p.end();
    pix.setDevicePixelRatio(2);
    QIcon icon(pix);
    icon.addPixmap(pix, QIcon::Normal, QIcon::On);
    return icon;
}

class HighlightPicker final : public QDialog {
  public:
    HighlightPicker(QWidget *parent, const QColor &current, std::function<void(QColor)> preview)
        : QDialog(parent), preview_(std::move(preview)) {
        setObjectName("highlightPicker");
        setWindowTitle("The Developer · Highlight colour");
        auto *body = new QVBoxLayout(this);
        body->setContentsMargins(22, 20, 22, 20);
        body->setSpacing(14);
        body->addWidget(heading("Highlight colour"));
        body->addWidget(label("Choose a colour for The Developer or enter a custom hex value."));
        auto *grid = new QGridLayout;
        grid->setSpacing(11);
        const int columns = screen()->availableGeometry().width() >= 840 ? 4 : 2;
        auto *scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto *content = new QWidget;
        grid->setContentsMargins(1, 1, 9, 9);
        content->setLayout(grid);
        for (int i = 0; i < int(std::size(highlights)); ++i) {
            const auto &item = highlights[i];
            auto *b = action(item.name, QString("swatch%1").arg(i));
            b->setCheckable(true);
            b->setIconSize(QSize(20, 20));
            b->setToolTip(QString("%1 · %2").arg(item.name, item.hex));
            buttons_[i] = b;
            grid->addWidget(b, i / columns, i % columns);
            connect(b, &QPushButton::toggled, this, [this, i] { choose(highlights[i].hex); });
        }
        scroll->setWidget(content);
        body->addWidget(scroll, 1);
        auto *custom = row(body);
        auto *caption = new QLabel("Custom hex");
        custom->addWidget(caption);
        edit_ = new QLineEdit;
        edit_->setObjectName("customHex");
        edit_->setAccessibleName("Custom hex colour");
        edit_->setPlaceholderText("#RRGGBB");
        edit_->setMaximumWidth(154);
        caption->setBuddy(edit_);
        custom->addWidget(edit_);
        custom->addStretch();
        sample_ = label({});
        sample_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        custom->addWidget(sample_);
        auto *bottom = row(body);
        auto *reset = action("Use default", "defaultColour");
        auto *cancel = action("Cancel", "cancelColour");
        apply_ = action("Use colour", "applyColour");
        bottom->addWidget(reset);
        bottom->addStretch();
        bottom->addWidget(cancel);
        bottom->addWidget(apply_);
        connect(reset, &QPushButton::clicked, this, [this] { choose(highlights[0].hex); });
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        connect(apply_, &QPushButton::clicked, this, &QDialog::accept);
        connect(edit_, &QLineEdit::textChanged, this, [this] { sync(); });
        connect(edit_, &QLineEdit::returnPressed, this, [this] {
            if (apply_->isEnabled()) accept();
        });
        choose(current.name());
        applyBlocks(this);
        resize(available(parent, {columns == 4 ? 822 : 528, columns == 4 ? 474 : 682}));
    }

  private:
    void choose(const QString &hex) {
        const QSignalBlocker guard(edit_);
        edit_->setText(hex.toUpper());
        sync();
    }
    void sync() {
        const auto fill = parseHighlight(edit_->text());
        apply_->setEnabled(fill.isValid());
        QString name = fill.isValid() ? "Custom" : "Use #RRGGBB";
        for (int i = 0; i < int(buttons_.size()); ++i) {
            const bool selected = fill == QColor(highlights[i].hex);
            const QSignalBlocker guard(buttons_[i]);
            buttons_[i]->setChecked(selected);
            buttons_[i]->setIcon(colourChip(QColor(highlights[i].hex), selected));
            if (selected) name = highlights[i].name;
        }
        sample_->setText(name);
        if (fill.isValid()) preview_(fill);
    }
    std::array<QPushButton *, std::size(highlights)> buttons_;
    QLineEdit *edit_;
    QLabel *sample_;
    QPushButton *apply_;
    std::function<void(QColor)> preview_;
};
} // namespace

class VoiceMeter final : public QWidget {
  public:
    explicit VoiceMeter(bool output = false) : output_(output) {
        setAccessibleName(output ? "Filtered microphone output" : "Level before sensitivity and gain");
        setAccessibleDescription("Silent");
        setToolTip(output ? "Peak level sent to Vocum Microphone after volume and gain."
                          : "The marker shows the live opening threshold.");
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setFixedHeight(18);
    }
    void showLevel(int db, int threshold, bool continuous, const QString &reading) {
        if (accessibleDescription() != reading) setAccessibleDescription(reading);
        if (db_ == db && threshold_ == threshold && continuous_ == continuous) return;
        db_ = db;
        threshold_ = threshold;
        continuous_ = continuous;
        update();
    }

  protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        const QRectF bar(2, 4, width() - 4, 10);
        auto fraction = [](int db) { return std::clamp((db + 80.) / 80., 0., 1.); };
        paintMeter(p, bar, output_, fraction(db_), continuous_);
        if (threshold_ >= -80) {
            const auto x = qRound(bar.left() + bar.width() * fraction(threshold_));
            p.fillRect(x - 2, 0, 5, height(), currentStyle().surface);
            p.fillRect(x - 1, 0, 3, height(), currentStyle().colors.ink);
        }
    }

  private:
    int db_ = -100, threshold_ = -100;
    bool output_, continuous_ = false;
};

SettingsDialog::SettingsDialog(QWidget *parent, Preferences saved, Updates &updates,
                               std::function<void(const Appearance &)> preview, std::function<void()> refresh,
                               std::function<void(const AudioSettings &)> previewAudio, std::function<void(bool, bool)> listen,
                               std::function<void()> scanGpus)
    : AeroDialog(parent), saved_(std::move(saved)), look_(saved_.look), updates_(updates),
      preview_(std::move(preview)), refresh_(std::move(refresh)), previewAudio_(std::move(previewAudio)),
      listen_(std::move(listen)), scanGpus_(std::move(scanGpus)), draftInput_(saved_.input) {
    setObjectName("vocumSettings");
    setWindowTitle(appTitle() + " settings");
    setModal(true);
    auto *shell = new QVBoxLayout(this);
    shell->setContentsMargins(0, 0, 0, 0);
    shell->setSpacing(0);
    auto *body = row(shell);
    body->setSpacing(0);
    shell->setStretch(0, 1);
    auto *side = new QFrame;
    side->setObjectName("navigation");
    auto *nav = new QVBoxLayout(side);
    nav->setContentsMargins(14, 18, 14, 14);
    nav->setSpacing(6);
    auto *title = row(nav);
    title->setContentsMargins(7, 0, 0, 11);
    logo_ = new QLabel;
    title->addWidget(logo_);
    title->addWidget(heading("Settings"));
    navigation_ = new QButtonGroup(this);
    for (int i = 0; i < int(std::size(sections)); ++i) {
        const QString title = sections[i].name;
        auto *button = action(QString(title).replace("&", "&&"), i == Voice ? "navVoice" : "nav" + title);
        button->setAccessibleName(title);
        button->setCheckable(true);
        button->setProperty("nav", true);
        button->setIconSize({20, 20});
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        navigation_->addButton(button, i);
        nav->addWidget(button);
    }
    nav->addStretch();
    auto *version = label("Vocum " + qApp->applicationVersion());
    version->setAlignment(Qt::AlignCenter);
    nav->addWidget(version);
    auto *sidebar = new QScrollArea;
    sidebar->setFrameShape(QFrame::NoFrame);
    sidebar->setWidgetResizable(true);
    sidebar->setWidget(side);
    glassSidebar_ = sidebar;
    side->setAutoFillBackground(false);
    sidebar->viewport()->setAutoFillBackground(false);
    sidebar->setFixedWidth(qMax(196, side->minimumSizeHint().width() + 10));
    body->addWidget(sidebar);
    stack_ = new QStackedWidget;
    body->addWidget(stack_, 1);
    // AT-SPI can toggle a checkable button without sending a click.
    connect(navigation_, &QButtonGroup::idToggled, this, [this](int i, bool checked) {
        if (checked && i != stack_->currentIndex()) select(Page(i));
    });

    buildAppearance();
    buildThemes();
    buildMicrophone();
    buildVoice();
    buildCheck();
    buildStartup();
    buildUpdates();
    buildCompatibility();
    buildAbout();
    audioChanged(false);
    auto *footer = new QFrame;
    footer->setObjectName("footer");
    auto *buttons = new QHBoxLayout(footer);
    buttons->setContentsMargins(20, 13, 20, 15);
    buttons->setSpacing(12);
    auto *defaults = action("Restore defaults", "restoreDefaults");
    auto *cancel = action("Cancel", "cancelSettings");
    auto *save = action("Save settings", "saveSettings");
    buttons->addWidget(defaults);
    buttons->addStretch();
    buttons->addWidget(cancel);
    buttons->addWidget(save);
    shell->addWidget(footer);
    connect(defaults, &QPushButton::clicked, this, &SettingsDialog::reset);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(save, &QPushButton::clicked, this, &QDialog::accept);
    this->preview();
    select(AppearancePage);
    resize(available(parent, QSize(828, 650)));
}

QVBoxLayout *SettingsDialog::page(Page index, const QString &summary) {
    auto *area = new QScrollArea;
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    auto *content = new QWidget;
    content->setObjectName("settingsPage");
    auto *column = new QVBoxLayout(content);
    column->setContentsMargins(24, 20, 24, 20);
    column->setSpacing(14);
    column->setAlignment(Qt::AlignTop);
    if (index != Voice && index != Themes) column->addWidget(heading(sections[index].name));
    if (!summary.isEmpty()) column->addWidget(label(summary, "description"));
    area->setWidget(content);
    stack_->insertWidget(index, area);
    return column;
}

void SettingsDialog::buildAppearance() {
    auto *column = page(AppearancePage, "Choose your window layout, theme and signal meters.");
    column->addWidget(label("Window layout", "section"));
    auto *choices = row(column);
    layouts_ = new QButtonGroup(this);
    for (int id : {0, 1}) {
        auto *tile = new Tile(id ? "Dock" : "Orbit", look_.theme, true, id);
        tile->setObjectName(id ? "layoutDock" : "layoutOrbit");
        tile->setToolTip(id ? "A horizontal bar with collapsible microphone controls"
                            : "A central suppression dial");
        layouts_->addButton(tile, id);
        choices->addWidget(tile);
    }
    layouts_->button(look_.dock)->setChecked(true);
    auto *theme = row(card(column));
    theme->addWidget(new Sample(Sample::ThemeArt));
    auto *words = new QVBoxLayout;
    words->setSpacing(3);
    words->addWidget(label("Current theme"));
    words->addWidget(name_ = label({}, "section"));
    theme->addLayout(words, 1);
    auto *browse = action("Browse themes…", "browseThemes");
    connect(browse, &QPushButton::clicked, this, [this] { select(Themes); });
    theme->addWidget(browse);
    auto *signal = card(column);
    auto *meter = row(signal);
    meter->addWidget(label("Signal meters", "section"), 1);
    auto *sample = new Sample(Sample::Meters);
    meter->addWidget(sample);
    meters_ = combo("Signal meters", "meterStyle");
    meters_->addItems({"Segments", "Continuous"});
    meters_->setMinimumWidth(164);
    meters_->setCurrentIndex(look_.continuous);
    sample->continuous = look_.continuous;
    meter->addWidget(meters_);
    reduced_ = check("Reduce motion", "reduceMotion");
    reduced_->setChecked(look_.reduceMotion);
    signal->addWidget(reduced_);
    signal->addWidget(label("Keep artwork still while the microphone levels update."));
    connect(meters_, &QComboBox::currentIndexChanged, this, [this, sample](int i) {
        sample->continuous = look_.continuous = i;
        sample->update();
        preview_(look_);
    });
    connect(reduced_, &QCheckBox::toggled, this, [this](bool checked) {
        look_.reduceMotion = checked;
        preview_(look_);
    });
}

void SettingsDialog::buildThemes() {
    auto *column = page(Themes, {});
    column->setContentsMargins(24, 16, 24, 12);
    column->setSpacing(10);
    auto *header = row(column);
    auto *title = heading(sections[Themes].name);
    header->addWidget(title, 1);
    // Keep the optional highlight control beside the title so showing it
    // never adds another row below the fourth row of themes.
    highlightRow_ = new QWidget;
    auto *picker = new QHBoxLayout(highlightRow_);
    picker->setContentsMargins(0, 0, 0, 0);
    picker->setSpacing(10);
    picker->addWidget(label("Highlight colour"));
    highlight_ = action({}, "chooseHighlight");
    highlight_->setIconSize({20, 20});
    picker->addWidget(highlight_);
    header->addWidget(highlightRow_);
    spectrumRow_ = new QWidget;
    auto *accents = new QHBoxLayout(spectrumRow_);
    accents->setContentsMargins(0, 0, 0, 0);
    accents->addWidget(label("Accent colour"));
    spectrum_ = combo("Spectrum accent colour", "spectrumAccent");
    spectrum_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    for (const auto &accent : spectrumAccents)
        spectrum_->addItem(colourChip(QColor(accent.fill), false), accent.name);
    spectrum_->setCurrentText(look_.spectrum);
    connect(spectrum_, &QComboBox::currentTextChanged, this, [this](const QString &name) {
        look_.spectrum = spectrumAccent(name).name;
        preview();
    });
    accents->addWidget(spectrum_);
    header->addWidget(spectrumRow_);
    title->setMinimumHeight(spectrum_->sizeHint().height());
    column->addWidget(label("Preview a theme across Vocum. Cancel restores your previous colours.", "description"));
    themes_ = new QButtonGroup(this);
    auto *tiles = new QGridLayout;
    tiles->setSpacing(9);
    for (const auto &s : themeList()) {
        const int cell = s.id == Theme::Spectrum ? 0 : int(s.id);
        auto *item = new Tile(s.name, s.id);
        item->setObjectName("theme-" + themeSlug(s.id));
        themes_->addButton(item, int(s.id));
        tiles->addWidget(item, cell / 3, (cell % 3) * 2, 1, 2);
    }
    for (int col = 0; col < 6; ++col)
        tiles->setColumnStretch(col, 1);
    column->addLayout(tiles);
    // Arrow navigation inside an exclusive button group can bypass the
    // scroll area's Tab handling. Keep the newly focused tile in view.
    auto *gallery = static_cast<QScrollArea *>(stack_->widget(Themes));
    connect(qApp, &QApplication::focusChanged, gallery, [gallery](QWidget *, QWidget *now) {
        if (!now || !gallery->isAncestorOf(now)) return;
        // The Developer changes the header and style. Wait for
        // that layout pass and always re-read focus in case the page closed.
        QMetaObject::invokeMethod(gallery, [gallery] {
            auto *focused = QApplication::focusWidget();
            if (focused && gallery->widget()->isAncestorOf(focused))
                gallery->ensureWidgetVisible(focused, 8, 10);
        }, Qt::QueuedConnection);
    });
    connect(themes_, &QButtonGroup::idToggled, this, [this](int index, bool checked) {
        if (!checked || look_.theme == Theme(index)) return;
        look_.theme = Theme(index);
        themeChosen_ = true;
        preview();
    });
    // Explicitly reselecting the fallback theme also replaces a retired preference.
    connect(themes_, &QButtonGroup::idClicked, this, [this] { themeChosen_ = true; });
    connect(highlight_, &QPushButton::clicked, this, &SettingsDialog::chooseColour);
}

void SettingsDialog::buildMicrophone() {
    auto *column = page(Microphone, {});
    column->setContentsMargins(24, 16, 24, 12);
    column->setSpacing(10);
    audioLock_ = label("Stop filtering in the main window to change your microphone.");
    column->addWidget(audioLock_);
    auto *source = card(column);
    source->addWidget(label("Input microphone", "section"));
    auto *inputs = row(source);
    input_ = combo("Input microphone", "settingsInput");
    input_->setPlaceholderText("Select a microphone");
    input_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    input_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    inputs->addWidget(input_, 1);
    refreshButton_ = action("Refresh", "refreshInputs");
    inputs->addWidget(refreshButton_);
    connect(refreshButton_, &QPushButton::clicked, this, [this] {
        refresh_();
        gpuHint_->setText("Looking for compatible NVIDIA GPUs…");
        scanGpus_();
    });
    lowLatency_ = check("Request shorter PipeWire buffers", "lowLatency");
    lowLatency_->setChecked(saved_.lowLatency);
    source->addWidget(lowLatency_);
    source->addWidget(label("Requests 128 frames at 48 kHz. Turn off if audio crackles."));
    auto *processing = card(column);
    processing->addWidget(label("NVIDIA processing GPU", "section"));
    gpuChoice_ = combo("NVIDIA processing GPU", "processingGpu");
    gpuChoice_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    gpuChoice_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    gpuChoice_->addItem("Automatic", QString());
    if (!saved_.gpu.isEmpty()) {
        gpuChoice_->addItem("Saved GPU · checking availability…", saved_.gpu);
        gpuChoice_->setCurrentIndex(1);
    }
    processing->addWidget(gpuChoice_);
    auto *hint = row(processing);
    hint->addWidget(gpuHint_ = label("Looking for compatible NVIDIA GPUs…"), 1);
    hint->addWidget(cpuChoice_ = action("Use Cadence", "useCadence"));
    cpuChoice_->hide();
    connect(cpuChoice_, &QPushButton::clicked, this, [this] {
        gpuChoice_->setCurrentIndex(0);
        model_->setCurrentIndex(model_->findData("cadence"));
        gpuHint_->setText("Cadence can filter on the CPU. Save to keep this choice.");
    });
    connect(gpuChoice_, &QComboBox::currentIndexChanged, this, [this] {
        gpuChoice_->setToolTip(Qt::convertFromPlainText(gpuChoice_->currentText()));
        gpuHint_->setText(gpuChoice_->currentIndex() == 0 ? "Automatic uses the first available compatible NVIDIA GPU."
            : gpuChoice_->currentData(Qt::UserRole + 1).toBool()
                ? "This GPU is unavailable. Select Automatic or reconnect it before filtering."
                : "Vocum will use this GPU even if the device order changes.");
    });
    auto *destination = card(column);
    destination->addWidget(label("Vocum Microphone", "section"));
    destination->addWidget(
        label("Select this input in your calling or recording app after filtering starts."));
    auto *voice = action("Open Voice && Filter", "openVoice");
    destination->addWidget(voice, 0, Qt::AlignLeft);
    connect(voice, &QPushButton::clicked, this, [this] { select(Voice); });
    connect(input_, &QComboBox::currentIndexChanged, this, [this] {
        draftInput_ = selectedInput();
        describe();
        // A missing saved mic can be replaced in this dialog before Save.
        if (input_->isEnabled()) {
            listenButton_->setEnabled(input_->currentIndex() >= 0);
            listenSource_->setEnabled(input_->currentIndex() >= 0);
            if (!checking_) syncCheck(false, input_->currentIndex() >= 0, "Select a microphone first.");
        }
    });
}

bool SettingsDialog::lowLatency() const { return lowLatency_->isChecked(); }
QString SettingsDialog::selectedGpu() const { return gpuChoice_->currentData().toString(); }

void SettingsDialog::setGpus(const QJsonArray &devices) {
    const auto preferred = selectedGpu();
    QHash<QString, int> occurrences, addresses;
    for (const auto &entry : devices) {
        ++occurrences[entry.toObject().value("id").toString()];
        ++addresses[entry.toObject().value("bus").toString()];
    }
    gpuChoice_->clear();
    gpuChoice_->addItem("Automatic", QString());
    for (const auto &entry : devices) {
        const auto gpu = entry.toObject();
        const auto id = gpu.value("id").toString();
        const auto name = gpu.value("name").toString().trimmed();
        const auto bus = gpu.value("bus").toString();
        if (id.isEmpty() || id.contains(QChar::Null) || occurrences[id] != 1 || name.isEmpty()) continue;
        QString caption = name;
        if (!bus.isEmpty()) caption += "  ·  PCI " + bus;
        if (bus.isEmpty() || addresses[bus] > 1) caption += "  ·  " + id.right(8);
        gpuChoice_->addItem(caption, id);
    }
    const int count = gpuChoice_->count() - 1;
    if (!preferred.isEmpty() && gpuChoice_->findData(preferred) < 0) {
        gpuChoice_->addItem("Saved GPU · unavailable", preferred);
        gpuChoice_->setItemData(gpuChoice_->count() - 1, true, Qt::UserRole + 1);
    }
    gpuChoice_->setCurrentIndex(gpuChoice_->findData(preferred));
    cpuChoice_->setVisible(!count);
    if (!count && preferred.isEmpty())
        gpuHint_->setText("No selectable GPU found. Choose Cadence and Automatic to filter on the CPU.");
}

void SettingsDialog::buildVoice() {
    auto *column = page(Voice, {});
    column->setContentsMargins(24, 16, 24, 12);
    column->setSpacing(10);
    auto *header = row(column);
    header->addWidget(heading(sections[Voice].name), 1);
    auto *calls = action("Use call settings", "callPreset");
    calls->setToolTip("Select automatic sensitivity and gain at −22 dBFS. Keep your volume, filter and echo choices.");
    listenSource_ = combo("Headphone source", "listenSource");
    listenSource_->addItem("Filtered", false);
    listenSource_->addItem("Raw input", true);
    listenSource_->setToolTip("Compare the original microphone with Vocum’s output. This only changes your headphones.");
    header->addWidget(listenSource_);
    listenButton_ = action("Listen", "settingsListen");
    listenButton_->setCheckable(true);
    listenButton_->setToolTip("Use headphones to avoid feedback. Listening pauses speaker echo cancellation.");
    header->addWidget(listenButton_);
    column->addWidget(listenHint_ = label({}, "description"));
    connect(listenButton_, &QPushButton::toggled, this, [this](bool checked) {
        listen_(checked, listenSource_->currentData().toBool());
    });
    connect(listenSource_, &QComboBox::currentIndexChanged, this, [this] {
        if (listenButton_->isChecked()) listen_(true, listenSource_->currentData().toBool());
    });

    auto slider = [](const char *id, const char *name, int lo, int hi) {
        auto *s = new QSlider(Qt::Horizontal);
        s->setObjectName(id);
        s->setAccessibleName(name);
        s->setRange(lo, hi);
        s->setPageStep(3);
        return s;
    };
    auto audioCard = [column] {
        auto *layout = card(column);
        layout->setContentsMargins(16, 12, 16, 12);
        layout->setSpacing(9);
        return layout;
    };
    auto *volumeCard = audioCard();
    auto *volumeRow = row(volumeCard);
    volumeRow->addWidget(label("Microphone volume", "section"));
    volume_ = slider("voiceVolume", "Microphone volume in dB", VoiceSettings::minVolume, VoiceSettings::maxVolume);
    volume_->setToolTip("Adjust Vocum Microphone after automatic gain. Your device's hardware level stays unchanged.");
    volumeRow->addWidget(volume_, 2);
    volumeReset_ = action("0 dB", "resetVolume");
    volumeReset_->setMinimumWidth(98);
    volumeReset_->setAccessibleName("Reset microphone volume to 0 dB");
    volumeReset_->setToolTip("Reset volume to 0 dB");
    volumeRow->addWidget(volumeReset_);
    connect(volumeReset_, &QPushButton::clicked, this, [this] { volume_->setValue(0); });
    auto *output = row(volumeCard);
    output->addWidget(label("Output"));
    output->addWidget(outputMeter_ = new VoiceMeter(true), 1);
    output->addWidget(outputLevel_ = label({}, "voiceOutputLevel"));
    outputLevel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    outputLevel_->setMinimumWidth(98);
    boostWarning_ = label("Above +12 dB your voice may distort or be too loud for listeners. Check your level before a call.",
                          "boostWarning");
    volumeCard->addWidget(boostWarning_);

    auto *filter = audioCard();
    auto *modelRow = row(filter);
    modelRow->addWidget(label("Noise filter", "section"));
    model_ = combo("Noise filter", "settingsModel");
    model_->addItem("Cadence", "cadence");
    model_->addItem("Temporal", "temporal");
    modelRow->addWidget(model_);
    modelRow->addWidget(label("Suppression"));
    strength_ = slider("settingsStrength", "Noise suppression percentage", 0, 100);
    strength_->setToolTip("0% turns off noise suppression. Volume, gain, rumble, echo and a manual threshold still apply.");
    modelRow->addWidget(strength_, 1);
    modelRow->addWidget(percentage_ = label({}, "percentage"));
    percentage_->setMinimumWidth(48);
    percentage_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    filter->addWidget(modelHint_ = label({}, "modelHint"));
    auto *options = row(filter);
    echo_ = check("Cancel speaker echo", "settingsEcho");
    echo_->setToolTip("Use desktop playback to reduce speaker sound picked up by your microphone. Pauses while listening.");
    options->addWidget(echo_, 1);
    lowCut_ = check("Reduce rumble below 70 Hz", "voiceLowCut");
    lowCut_->setToolTip("With Automatic sensitivity, low-frequency gusts from a fan are less likely to open "
                        "the microphone or keep it open after speech.");
    options->addWidget(lowCut_, 1);

    auto *gate = audioCard();
    auto *mode = row(gate);
    mode->addWidget(label("Input sensitivity", "section"), 1);
    sensitivity_ = combo("Input sensitivity", "voiceSensitivity");
    sensitivity_->addItems({"Always open", "Automatic", "Manual"});
    mode->addWidget(sensitivity_);
    mode->addWidget(calls);
    auto *hint = row(gate);
    hint->addWidget(sensitivityHint_ = label({}), 1);
    hint->addWidget(nearby_ = check("Prefer nearby speech", "voiceNearby"));
    nearby_->setToolTip("After a clear phrase, make much quieter voices less likely to reopen the mic. "
                        "Quiet words may also be missed. This does not recognise speakers.");
    auto *manual = row(gate);
    manual->addWidget(opening_ = label({}, "percentage"));
    threshold_ = slider("voiceThreshold", "Opening threshold in dBFS", VoiceSettings::minThreshold,
                        VoiceSettings::maxThreshold);
    manual->addWidget(threshold_, 2);
    gate->addWidget(voiceMeter_ = new VoiceMeter);
    gate->addWidget(voiceStatus_ = label({}, "voiceStatus"));
    gate->addWidget(voiceWarning_ = label("Input may be clipping. Lower the gain on your microphone.", "voiceWarning"));
    auto *level = row(gate);
    autoGain_ = check("Automatic gain control", "voiceGain");
    autoGain_->setToolTip("Even out quiet and loud speech before applying microphone volume.");
    level->addWidget(autoGain_);
    level->addWidget(targetLevel_ = label({}, "percentage"));
    target_ = slider("voiceTarget", "Speech target in dBFS", VoiceSettings::minTarget, VoiceSettings::maxTarget);
    level->addWidget(target_, 1);
    connect(calls, &QPushButton::clicked, this, [this] {
        auto value = audio();
        value.voice.sensitivity = Sensitivity::Automatic;
        value.voice.autoGain = true;
        value.voice.target = VoiceSettings{}.target;
        setAudio(value);
        audioChanged();
    });
    setAudio(saved_.audio);
    for (auto *c : {sensitivity_, model_})
        connect(c, &QComboBox::currentIndexChanged, this, [this] { audioChanged(); });
    for (auto *c : {autoGain_, lowCut_, echo_, nearby_})
        connect(c, &QCheckBox::toggled, this, [this] { audioChanged(); });
    for (auto *s : {target_, threshold_, strength_, volume_})
        connect(s, &QSlider::valueChanged, this, [this] { audioChanged(); });
    setVoiceLevels({});
}

AudioSettings SettingsDialog::audio() const {
    AudioSettings value;
    value.model = model_->currentData().toString();
    value.strength = strength_->value();
    value.echo = echo_->isChecked();
    value.voice.sensitivity = Sensitivity(sensitivity_->currentIndex());
    value.voice.threshold = threshold_->value();
    value.voice.autoGain = autoGain_->isChecked();
    value.voice.target = target_->value();
    value.voice.lowCut = lowCut_->isChecked();
    value.voice.volumeDb = volume_->value();
    value.voice.nearby = nearby_->isChecked();
    return value;
}

void SettingsDialog::setAudio(const AudioSettings &value) {
    // Apply a preset as one snapshot, without sending intermediate settings.
    loadingAudio_ = true;
    model_->setCurrentIndex(model_->findData(value.model));
    strength_->setValue(value.strength);
    echo_->setChecked(value.echo);
    sensitivity_->setCurrentIndex(int(value.voice.sensitivity));
    threshold_->setValue(value.voice.threshold);
    autoGain_->setChecked(value.voice.autoGain);
    target_->setValue(value.voice.target);
    lowCut_->setChecked(value.voice.lowCut);
    nearby_->setChecked(value.voice.nearby);
    volume_->setValue(value.voice.volumeDb);
    loadingAudio_ = false;
}

void SettingsDialog::audioChanged(bool send) {
    if (loadingAudio_) return;
    const auto value = audio();
    const auto mode = value.voice.sensitivity;
    const bool manual = mode == Sensitivity::Manual;
    nearby_->setVisible(mode == Sensitivity::Automatic);
    nearby_->setEnabled(value.strength > 0);
    sensitivityHint_->setText(manual ? "A manual threshold can close the mic even at 0% suppression."
        : mode == Sensitivity::Automatic
            ? value.strength == 0 ? "At 0% the mic stays open. Gain, volume and other effects still apply."
              : value.strength < VoiceSettings::fullGateStrength
                  ? "Below 85% some room sound passes through between words."
                  : value.voice.nearby ? "Quieter voices and soft starts may be missed."
                                       : "Quiet the gaps between words."
        : "The mic stays open. At 0% noise suppression is off.");
    opening_->setText(QString("Open at %1 dBFS").arg(threshold_->value()));
    opening_->setVisible(manual);
    threshold_->setVisible(manual);
    targetLevel_->setText(QString("Target %1 dBFS").arg(target_->value()));
    targetLevel_->setVisible(autoGain_->isChecked());
    target_->setVisible(autoGain_->isChecked());
    const int volume = volume_->value();
    volumeReset_->setText(QString("%1%2 dB").arg(volume > 0 ? "+" : "").arg(volume));
    const bool high = volume > VoiceSettings::warnVolume;
    boostWarning_->setVisible(high);
    volume_->setAccessibleDescription(volumeReset_->text() + (high ? ". " + boostWarning_->text() : QString()));
    describe();
    if (send) previewAudio_(value);
}

void SettingsDialog::syncListen(bool listening, bool available, bool canSwitch, bool raw, const QString &message) {
    const QSignalBlocker guard(listenButton_);
    const QSignalBlocker sourceGuard(listenSource_);
    if (listening) listenSource_->setCurrentIndex(raw ? 1 : 0);
    listenSource_->setEnabled(available && canSwitch);
    listenButton_->setChecked(listening);
    listenButton_->setEnabled(available);
    listenButton_->setText(listening ? "Stop listening" : "Listen");
    listenHint_->setText(message);
}

QString SettingsDialog::selectedInput() const { return input_->currentData().toString(); }

void SettingsDialog::setVoiceLevels(const QJsonObject &levels) {
    if (timing_) showTiming(levels);
    const bool available = levels.value("levelDb").isDouble();
    const auto db = qRound(levels.value("levelDb").toDouble(-100));
    const auto threshold = qRound(levels.value("thresholdDb").toDouble(-100));
    const auto gain = qRound(levels.value("gainDb").toDouble());
    const bool rawOnly = levels.value("inputOnly").toBool();
    const auto peak = rawOnly ? 0. : levels.value("output").toDouble();
    const bool signal = peak > 0 && std::isfinite(peak);
    const double outputDb = signal ? 20 * std::log10(peak) : -100;
    const QString reading = !available || rawOnly ? "—"
                            : !signal            ? "Silent"
                            : outputDb < -99     ? "<-99 dBFS"
                                                 : QString("%1 dBFS").arg(qRound(outputDb));
    outputMeter_->showLevel(qRound(outputDb), -100, look_.continuous, reading);
    outputLevel_->setText(reading);
    voiceMeter_->showLevel(db, threshold, look_.continuous, db <= -100 ? "Silent" : QString::number(db) + " dBFS");
    QStringList details;
    if (available) {
        details << (db <= -100 ? "Silent" : QString("Level %1 dBFS").arg(db));
        if (threshold > -100) {
            const bool soft = levels.value("softGate").toBool();
            details << (levels.value("gateOpen").toBool() || (soft && !levels.value("strength").toInt())
                        ? "Open" : soft ? "Reduced" : "Closed");
            details << QString("Threshold %1 dBFS").arg(threshold);
        }
        if (rawOnly) details << "Raw input";
        else if (autoGain_->isChecked())
            details << QString("Gain %1%2 dB").arg(gain > 0 ? "+" : "").arg(gain);
        if (levels.value("limiting").toBool()) details << "Limiting";
    } else details << "Listen or start filtering to see the live level.";
    voiceStatus_->setText(details.join("   ·   "));
    if (!available) clipWarning_ = 0;
    else if (levels.value("input").toDouble() >= .999) clipWarning_ = 20;
    else if (clipWarning_) --clipWarning_;
    voiceWarning_->setVisible(clipWarning_ > 0);
}

void SettingsDialog::buildCheck() {
    auto *column = page(Check, "Compare the same 10 seconds before and after filtering. Playback uses your default output. "
                               "Use headphones. Leaving this page erases both tracks.");
    auto *sample = card(column);
    auto *line = row(sample);
    line->addWidget(instructions_ = label({}, "section"), 1);
    line->addWidget(record_ = action("Start check", "recordCheck"));
    progress_ = new QProgressBar;
    progress_->setAccessibleName("Mic check progress");
    progress_->setRange(0, 1000);
    progress_->setTextVisible(false);
    progress_->setFixedHeight(8);
    sample->addWidget(progress_);
    sample->addWidget(results_ = label({}));
    results_->setObjectName("checkResults");
    auto *play = row(sample);
    play->addWidget(original_ = action("Play original", "playOriginal"));
    play->addWidget(filtered_ = action("Play filtered", "playFiltered"));
    play->addWidget(stopReplay_ = action("Stop", "stopReplay"));
    play->addStretch();
    connect(record_, &QPushButton::clicked, this, [this] { checkAction(checking_ ? "clear" : "start"); });
    connect(original_, &QPushButton::clicked, this, [this] { checkAction("original"); });
    connect(filtered_, &QPushButton::clicked, this, [this] { checkAction("filtered"); });
    connect(stopReplay_, &QPushButton::clicked, this, [this] { checkAction("stop"); });
    syncCheck(false, false, {});
    auto *live = card(column);
    live->addWidget(label("Live timing", "section"));
    live->addWidget(timing_ = label({}));
    timing_->setObjectName("streamTiming");
    live->addWidget(bufferStatus_ = label({}));
    showTiming({});
}

void SettingsDialog::syncCheck(bool checking, bool available, const QString &message) {
    record_->setText(checking ? "Clear" : "Start check");
    record_->setEnabled(checking || available);
    if (checking && checking_) return;
    checking_ = checking;
    original_->setEnabled(false);
    filtered_->setEnabled(false);
    stopReplay_->setEnabled(false);
    progress_->setValue(0);
    instructions_->setText(checking ? "Getting the microphone ready…" :
                           available ? "Stay quiet for 2 seconds, then speak for 8." : "Check unavailable");
    results_->setText(checking || (available && message.isEmpty()) ?
        "Try saying “Five friends found fresh flowers.” Start softly and finish at your normal volume." : message);
}

void SettingsDialog::checkProgress(const QJsonObject &event) {
    if (!checking_) return;
    const auto state = event.value("state").toString();
    const int position = std::clamp(event.value("position").toInt(), 0, 1000);
    progress_->setValue(state == "ready" ? 1000 : position);
    if (state == "recording") {
        instructions_->setText(position < 200 ? QString("Stay quiet · %1 s").arg((299 - position) / 100)
                                             : QString("Speak now · %1 s left").arg((1099 - position) / 100));
        return;
    }
    const bool playing = state == "original" || state == "filtered";
    original_->setEnabled(state != "original");
    filtered_->setEnabled(state != "filtered");
    stopReplay_->setEnabled(playing);
    QString caption = playing ? QString("Playing %1 · %2 s").arg(state).arg(position / 100)
                              : QString("Check complete · microphone off");
    instructions_->setText(event.value("message").toString(caption));
    const auto reduction = event.value("reduction").toDouble();
    const auto change = event.value("change").toDouble();
    const QString noise = !event.value("quiet").toBool() ? "Background unclear. Try a steady, quiet start."
                          : event.value("silence").toBool() ? "Background below the meter floor after filtering."
                          : QString("Background %1 dB %2.").arg(std::abs(reduction), 0, 'f', 1)
                              .arg(reduction >= 0 ? "quieter" : "louder");
    const QString voice = !event.value("speech").toBool() ? "Too little contrast to measure speech."
                          : !event.value("passed").toBool() ? "No filtered voice detected. Check your sensitivity."
                          : QString("Spoken part %1 dBFS (%2%3 dB).")
                              .arg(event.value("voiceDb").toDouble(), 0, 'f', 1)
                              .arg(change >= 0 ? "+" : "").arg(change, 0, 'f', 1);
    const QString peak = event.value("clippedIn").toBool() ? "Input peaked. Lower your microphone gain."
                         : event.value("clippedOut").toBool() ? "Output peaked. Lower the output volume."
                         : "No clipped peaks detected.";
    results_->setText(noise + "\n" + voice + "\n" + peak);
}

void SettingsDialog::showTiming(const QJsonObject &levels) {
    if (!levels.contains("p95") || levels.value("inputOnly").toBool()) {
        timing_->setText("Start filtering to see processing time and audio interruptions here.");
        bufferStatus_->setText("Each audio block gives Vocum 10 ms to finish. Timing excludes your device and network.");
        return;
    }
    const int frames = levels.value("quantum").toInt();
    timing_->setText(QString("Processing (95th percentile)  %1 / 10 ms     ·     Queue  %2 ms\n"
                             "Late blocks  %3     ·     Underruns  %4     ·     Dropped samples  %5")
        .arg(levels.value("p95").toDouble(), 0, 'f', 2).arg(levels.value("queued").toInt() / 48., 0, 'f', 1)
        .arg(levels.value("late").toInteger()).arg(levels.value("underruns").toInt()).arg(levels.value("lost").toInteger()));
    const QString note = levels.value("muted").toBool() ? "Muted. Processing paused."
                       : levels.value("normalBuffers").toBool() ?
                             "Requested normal buffers temporarily. If this repeats, turn off shorter buffers in Microphone."
                       : levels.value("pressure").toBool() ? "Repeated delays. Try reducing the load on your computer."
                       : checking_ ? "Timings cover the private recording. Echo cancellation is off during a mic check."
                       : frames ? QString("Output buffer %1 frames. Counts cover this session.").arg(frames)
                                : "Waiting for a virtual microphone listener.";
    bufferStatus_->setText(note);
}

void SettingsDialog::buildStartup() {
    auto *column = page(Startup, "Choose what Vocum does at login and when you close the window.");
    auto *login = card(column);
    login->addWidget(label("At login", "section"));
    modes_ = new QButtonGroup(this);
    const QStringList choices{"Don’t start", "Open Vocum", "Start filtering"};
    const QStringList hints{"Launch Vocum yourself.", "Open the window with filtering off.",
                            "Start with the saved microphone, filter and strength."};
    for (int i = 0; i < choices.size(); ++i) {
        auto *b = new QRadioButton(choices[i]);
        b->setObjectName("loginMode" + QString::number(i));
        b->setToolTip(hints[i]);
        b->setAccessibleDescription(hints[i]);
        b->setCursor(Qt::PointingHandCursor);
        modes_->addButton(b, i);
        login->addWidget(b);
    }
    modes_->button(int(saved_.login))->setChecked(true);
    device_ = label({});
    login->addWidget(device_);
    connect(modes_, &QButtonGroup::idToggled, this, [this](int, bool checked) {
        if (checked) describe();
    });
    auto *close = card(column);
    close->addWidget(label("When closing", "section"));
    close_ = check("Minimise to tray when closing", "minimiseToTray");
    close_->setChecked(saved_.closeToTray);
    close->addWidget(close_);
    trayHint_ = label({});
    close->addWidget(trayHint_);
    column->addWidget(label("Beta and stable releases use separate login entries. Listening always starts off."));
}

void SettingsDialog::buildUpdates() {
    auto *column = page(UpdatePage, {});
    column->addWidget(updates_.edit(this, [this] { return choices() != saved_; }));
}

void SettingsDialog::showUpdates() {
    select(UpdatePage);
    navigation_->button(UpdatePage)->setFocus();
}

void SettingsDialog::done(int result) {
    if (!updates_.installing()) AeroDialog::done(result);
}

void SettingsDialog::buildCompatibility() {
    auto *column = page(Compatibility, {});
    column->setContentsMargins(24, 16, 24, 12);
    column->setSpacing(10);
    auto *feature = row(card(column));
    auto *mark = new QLabel;
    mark->setObjectName("cachyosLogo");
    mark->setAccessibleName("CachyOS logo");
    mark->setPixmap(QIcon(":/vocum/cachyos.svg").pixmap(QSize(46, 46), devicePixelRatioF()));
    feature->setSpacing(18);
    feature->addWidget(mark);
    auto *credit = new QVBoxLayout;
    credit->setSpacing(5);
    auto *built = label("Built & tested on CachyOS", "section");
    auto titleFont = built->font();
    titleFont.setPixelSize(17);
    built->setFont(titleFont);
    credit->addWidget(built);
    credit->addWidget(label("Logo © CachyOS project. Vocum is an independent app."));
    feature->addLayout(credit, 1);

    auto *desktop = card(column);
    desktop->addWidget(label("Bundled AppImage · Linux x86-64", "section"));
    desktop->addWidget(label("Use glibc 2.39+, OpenGL, PipeWire and WirePlumber. Cadence runs on the CPU. "
                             "Temporal requires NVIDIA CUDA (compute capability 5.2+)."));
    auto *matrix = new QGridLayout;
    matrix->setHorizontalSpacing(20);
    matrix->setVerticalSpacing(7);
    matrix->setColumnStretch(1, 1);
    auto add = [matrix](int line, const QString &name, const QString &details) {
        auto *distro = label(name, "section");
        distro->setWordWrap(false);
        matrix->addWidget(distro, line, 0, Qt::AlignTop);
        matrix->addWidget(label(details), line, 1);
    };
    add(0, "Debian", "13 · AppImage build environment");
    add(1, "Ubuntu", "24.04 LTS, 26.04 LTS and 26.10");
    add(2, "Fedora", "44 and 45");
    add(3, "Arch Linux", "Rolling release");
    desktop->addLayout(matrix);
    desktop->addWidget(label("Library checks ran in isolated environments."));

    auto *targets = card(column);
    targets->addWidget(label("Additional compatibility targets", "section"));
    targets->addWidget(label("Linux Mint 22.x (Ubuntu 24.04 base) and Bazzite (Desktop Mode) still need testing on native installations."));
    auto *support = row(column);
    auto link = [this, support](const char *caption, const char *name, const char *address) {
        auto *button = action(caption, name);
        const QUrl url(address);
        button->setToolTip(url.toString());
        connect(button, &QPushButton::clicked, this, [this, url] {
            if (!QDesktopServices::openUrl(url)) QMessageBox::information(this, "Vocum", url.toString());
        });
        support->addWidget(button);
    };
    link("Vocum wiki ↗", "openWiki", "https://vocum.app/wiki/");
    link("Open a GitHub issue ↗", "openIssue", "https://github.com/iruixos/Vocum/issues/new");
}

void SettingsDialog::buildAbout() {
    auto *column = page(About, {});
    column->setContentsMargins(24, 18, 24, 16);
    column->setSpacing(12);
    column->addWidget(new Sample(Sample::AboutArt));
    auto *origin = card(column);
    auto *title = row(origin);
    title->addWidget(label("What does Vocum mean?", "section"), 1);
    auto *dictionary = action("vōx on Wiktionary ↗", "openWiktionary");
    const QUrl entry("https://en.wiktionary.org/wiki/vox#Latin");
    dictionary->setToolTip(entry.toString());
    dictionary->setAccessibleName("Open the Latin entry for vōx on Wiktionary");
    dictionary->setProperty("flatTool", true);
    title->addWidget(dictionary);
    connect(dictionary, &QPushButton::clicked, this, [this, entry] {
        if (!QDesktopServices::openUrl(entry)) QMessageBox::information(this, "Wiktionary", entry.toString());
    });
    auto *definition =
        label(QStringLiteral(
                  "In Latin, vocum (vōcum) is the genitive plural form of vōx (\"voice,\" \"sound,\" or \"word\"), "
                  "meaning \"of voices\" or \"of words\"."),
              "vocumMeaning");
    definition->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    origin->addWidget(definition);
    auto *app = card(column);
    auto *version = row(app);
    version->addWidget(label(appTitle() + " · " + qApp->applicationVersion(), "section"), 1);
    auto *updates = action("Updates", "goUpdates");
    connect(updates, &QPushButton::clicked, this, &SettingsDialog::showUpdates);
    version->addWidget(updates);
    app->addWidget(gpu_ = label({}));
    app->addWidget(label("Audio stays local. Vocum saves no recordings or voice profiles."));
    auto *project = card(column);
    project->addWidget(label("Project · MIT licence", "section"));
    auto *links = row(project);
    links->addWidget(new BrandCredit(BrandCredit::Site::Vocum));
    links->addWidget(new BrandCredit(BrandCredit::Site::Iruixos));
    links->addStretch();
    auto *repo = action("GitHub", "openRepository");
    links->addWidget(repo);
    connect(repo, &QPushButton::clicked, this, [this] {
        if (!QDesktopServices::openUrl(QUrl("https://github.com/iruixos/Vocum")))
            QMessageBox::information(this, "Vocum on GitHub", "https://github.com/iruixos/Vocum");
    });
    auto *attributions = action("Attributions…", "openAttributions");
    links->addWidget(attributions);
    connect(attributions, &QPushButton::clicked, this, [this] { showAttributions(this); });
}

void SettingsDialog::select(Page index) {
    if (checking_ && index != Check && checkAction) checkAction("clear");
    stack_->setCurrentIndex(index);
    navigation_->button(index)->setChecked(true);
    if (index == Microphone && !gpuScanStarted_) {
        gpuScanStarted_ = true;
        scanGpus_();
    }
    const auto &s = currentStyle();
    for (int i = 0; i < int(std::size(sections)); ++i) {
        const auto ink = s.id == Theme::Aero ? (i == index ? s.hotInk : QColor(Qt::white))
                       : i == index && (s.developer() || s.id == Theme::Skyline) ? s.buttonInk() : s.hotInk;
        navigation_->button(i)->setIcon(glyph(sections[i].icon, ink));
    }
}

void SettingsDialog::syncSession(const Panel &panel, bool scanning, bool loginBusy, bool trayAvailable,
                                 const QString &gpu) {
    const auto &source = *panel.input;
    if (!scanning) {
        const QSignalBlocker guard(input_);
        // Keep the draft by ID across removal and reconnection. A refresh
        // must never silently substitute the panel's microphone for it.
        if (draftInput_.isEmpty()) {
            draftInput_ = source.currentData().toString();
            // The first device scan may finish after Settings opens. This
            // initial selection is not an edit to discard before a restart.
            if (saved_.input.isEmpty()) saved_.input = draftInput_;
        }
        input_->clear();
        for (int i = 0; i < source.count(); ++i)
            input_->addItem(source.itemText(i), source.itemData(i));
        const int pos = input_->findData(draftInput_);
        input_->setPlaceholderText(pos < 0 && !draftInput_.isEmpty() ? "Selected microphone unavailable"
                                                                     : "Select a microphone");
        input_->setCurrentIndex(pos);
    }
    input_->setEnabled(source.isEnabled());
    gpuChoice_->setEnabled(panel.refresh->isEnabled());
    cpuChoice_->setEnabled(panel.refresh->isEnabled());
    lowLatency_->setEnabled(panel.refresh->isEnabled());
    model_->setEnabled(panel.model->isEnabled());
    refreshButton_->setEnabled(panel.refresh->isEnabled());
    refreshButton_->setText(scanning ? "Scanning…" : "Refresh");
    audioLock_->setVisible(!panel.refresh->isEnabled() || (!scanning && !source.count()));
    audioLock_->setText(scanning ? "Looking for microphones…"
                        : !source.count() ? "No microphones found. Connect a microphone and refresh."
                                          : "Stop filtering or listening to change these settings.");
    for (auto *button : modes_->buttons())
        button->setEnabled(!scanning && !loginBusy);
    trayHint_->setText(trayAvailable ? "Click × to hide Vocum and keep filtering. Open it from the tray or choose "
                                       "Quit from its menu to stop and exit."
                                     : "No system tray is available. Closing exits Vocum. With a tray, × hides the "
                                       "window and keeps filtering until you choose Quit.");
    gpu_->setText("Linux x86-64 · Qt 6 · PipeWire · " + (gpu.isEmpty() ? "CPU or NVIDIA CUDA" : gpu));
    describe();
}

void SettingsDialog::describe() {
    input_->setToolTip(Qt::convertFromPlainText(input_->currentText()));
    auto *loginFilter = modes_->button(int(LoginMode::Filter));
    const bool selected = input_->currentIndex() >= 0;
    loginFilter->setEnabled(modes_->button(int(LoginMode::Open))->isEnabled() && selected);
    loginFilter->setToolTip(selected ? loginFilter->accessibleDescription() : "Choose a microphone first.");
    percentage_->setText(QString::number(strength_->value()) + "%");
    modelHint_->setText(model_->currentData() == "cadence"
                        ? "Cadence targets fan noise, hum and typing. It can run on the CPU."
                        : "Temporal targets typing during speech. It requires NVIDIA CUDA.");
    model_->setToolTip(modelHint_->text());
    if (modes_->checkedId() == int(LoginMode::Filter)) {
        const QString source =
            input_->currentIndex() < 0 ? "Select a microphone before starting at login" : input_->currentText();
        device_->setText(source + " · " + model_->currentText() + " at " + percentage_->text() +
                         (echo_->isChecked() ? " · Speaker echo on" : " · Speaker echo off"));
    } else
        device_->setText(modes_->checkedId() == int(LoginMode::Open) ? "Open the window with filtering off."
                                                                     : "Launch Vocum yourself when you need it.");
}

void SettingsDialog::preview() {
    preview_(look_);
    const auto &s = currentStyle();
    name_->setText(s.name);
    themes_->button(int(s.id))->setChecked(true);
    highlightRow_->setVisible(s.developer());
    spectrumRow_->setVisible(s.id == Theme::Spectrum);
    const QSignalBlocker blockAccent(spectrum_);
    spectrum_->setCurrentText(look_.spectrum);
    QString caption = "Custom";
    for (const auto &h : highlights)
        if (look_.highlight == QColor(h.hex)) caption = h.name;
    highlight_->setText(caption + " · " + look_.highlight.name().toUpper() + "…");
    highlight_->setAccessibleName("Highlight colour, " + caption + ", " + look_.highlight.name().toUpper());
    highlight_->setIcon(colourChip(look_.highlight, false));
    refreshButton_->setIcon(glyph(Glyph::Refresh, s.hotInk));
    listenButton_->setIcon(glyph(Glyph::Listen, s.hotInk));
    volumeReset_->setIcon(glyph(Glyph::Refresh, s.hotInk));
    for (auto *item : findChildren<QAbstractButton *>())
        if (auto *credit = dynamic_cast<BrandCredit *>(item)) credit->setTheme(s.id);
    logo_->setPixmap(windowIcon().pixmap(QSize(28, 28), devicePixelRatioF()));
    select(Page(stack_->currentIndex()));
    applyBlocks(this);
    update();
}

void SettingsDialog::chooseColour() {
    const auto original = look_.highlight;
    HighlightPicker picker(this, original, [this](QColor fill) {
        if (look_.highlight == fill) return;
        look_.highlight = fill;
        preview();
    });
    if (picker.exec() != QDialog::Accepted) {
        look_.highlight = original;
        preview();
    }
}

void SettingsDialog::reset() {
    themeChosen_ = true;
    look_ = {};
    layouts_->button(0)->setChecked(true);
    meters_->setCurrentIndex(0);
    if (gpuChoice_->isEnabled()) gpuChoice_->setCurrentIndex(0);
    if (lowLatency_->isEnabled()) lowLatency_->setChecked(false);
    reduced_->setChecked(false);
    close_->setChecked(false);
    AudioSettings defaults;
    if (!model_->isEnabled()) defaults.model = model_->currentData().toString();
    setAudio(defaults);
    audioChanged();
    if (modes_->button(0)->isEnabled()) modes_->button(0)->setChecked(true);
    updates_.resetPreferences();
    describe();
    preview();
}

Preferences SettingsDialog::choices() const {
    Preferences value = saved_;
    value.look = look_;
    value.look.dock = layouts_->checkedId() == 1;
    value.closeToTray = close_->isChecked();
    if (input_->currentIndex() >= 0) value.input = selectedInput();
    value.gpu = selectedGpu();
    value.lowLatency = lowLatency();
    value.audio = audio();
    if (modes_->checkedButton()->isEnabled()) value.login = LoginMode(modes_->checkedId());
    return value;
}
} // namespace vocum
