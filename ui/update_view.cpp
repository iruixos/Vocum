#include "update_view.hpp"
#include "art.hpp"
#include "theme.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QFile>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QStyle>
#include <QStyleHints>
#include <QTextBrowser>
#include <QVBoxLayout>
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
#include <QAccessibilityHints>
#endif

namespace vocum {

VersionButton::VersionButton(QWidget *parent) : QAbstractButton(parent) {
    setObjectName("vocumVersion");
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    pulse_.setObjectName("updatePulse");
    pulse_.setStartValue(0.);
    pulse_.setEndValue(1.);
    pulse_.setEasingCurve(QEasingCurve::SineCurve);
    pulse_.setDuration(2400);
    pulse_.setLoopCount(-1);
    connect(&pulse_, &QVariantAnimation::valueChanged, this, [this] { update(); });
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
    connect(QApplication::styleHints()->accessibility(), &QAccessibilityHints::motionPreferenceChanged,
            this, [this] { syncMotion(); });
#endif
}

void VersionButton::setRelease(const QString &installed, const QString &available, int percent) {
    installedLabel_ = "v" + installed;
    setText(percent >= 0 ? QString("↓ %1%").arg(percent) : installedLabel_);
    ready_ = !available.isEmpty();
    const auto downloading = QString("Downloading Vocum  ·  %1%").arg(percent);
    setAccessibleName(percent >= 0 ? downloading : "Vocum " + installed + " updates");
    setToolTip(percent >= 0 ? downloading : ready_ ? "Vocum " + available + " is ready to install" : "Open Vocum updates");
    setAccessibleDescription(toolTip());
    syncMotion();
    updateGeometry();
}

void VersionButton::setTheme(Theme theme) {
    theme_ = theme;
    syncMotion();
}

void VersionButton::syncMotion() {
    const bool animate = ready_ && isVisible() && !window()->isMinimized() && allowsMotion(*this) && theme_ != Theme::Developer;
    if (!animate) pulse_.stop();
    else if (pulse_.state() != QAbstractAnimation::Running) pulse_.start();
    update();
}

QSize VersionButton::sizeHint() const {
    // Reserve the dot and outline even when idle so a download cannot move the footer.
    return {qMax(fontMetrics().horizontalAdvance(installedLabel_),
                 fontMetrics().horizontalAdvance("↓ 100%")) + 36, fontMetrics().height() + 12};
}

void VersionButton::showEvent(QShowEvent *event) {
    QAbstractButton::showEvent(event);
    syncMotion();
}

void VersionButton::hideEvent(QHideEvent *event) {
    pulse_.stop();
    QAbstractButton::hideEvent(event);
}

void VersionButton::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        event->accept();
        if (!event->isAutoRepeat()) click();
    } else QAbstractButton::keyPressEvent(event);
}

void VersionButton::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto &c = themeColors(theme_);
    const qreal t = pulse_.state() == QAbstractAnimation::Running ? pulse_.currentValue().toReal() : 1.;
    const bool hover = underMouse() || hasFocus();
    if (ready_ || hover) {
        auto fill = c.focus, outline = c.focus;
        fill.setAlphaF(ready_ ? .06 + .14 * t : .08);
        outline.setAlphaF(hover ? 1. : .35 + .6 * t);
        if (theme_ == Theme::Developer) {
            fill = currentStyle().raised;
            outline = c.focus;
        }
        p.setBrush(fill);
        p.setPen(QPen(outline, hasFocus() ? 2. : 1.));
        const auto radius = currentStyle().radius(height()/2);
        p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), radius, radius);
    }
    if (ready_) {
        p.setPen(Qt::NoPen);
        p.setBrush(c.focus);
        p.drawEllipse(QPointF(13., height()/2.), 2.5 + 1.7*t, 2.5 + 1.7*t);
    }
    QColor textColor = hover ? c.ink : c.muted;
    if (ready_) {
        const auto blend = [t](int a, int b) { return qRound(a + t * (b - a)); };
        textColor = QColor(blend(c.ink.red(), c.focus.red()), blend(c.ink.green(), c.focus.green()),
                           blend(c.ink.blue(), c.focus.blue()));
    }
    p.setPen(textColor);
    QFont f = font();
    f.setUnderline(!ready_);
    p.setFont(f);
    p.drawText(rect().adjusted(ready_ ? 12 : 0, 0, 0, 0), Qt::AlignCenter, text());
}

namespace {

QLabel *line(const QString &text, const char *name = "muted") {
    auto *label = new QLabel(text);
    label->setObjectName(name);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    return label;
}

QPushButton *action(const QString &text, const char *name) {
    auto *button = new QPushButton(text);
    button->setObjectName(name);
    // Opening a notice while someone is typing must never confirm a restart.
    button->setAutoDefault(false);
    button->setDefault(false);
    return button;
}

// The update dialog lives as long as the panel. Draw the current theme
// and Developer highlight even if they changed after this dialog was built.
class UpdateMark final : public QWidget {
public:
    explicit UpdateMark(QWidget *owner) : QWidget(owner) {
        setObjectName("updateMark");
        setFixedSize(52, 40);
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        paintMark(painter, QRectF(rect()).adjusted(1, 4, -1, -4), currentStyle());
    }
};

QLabel *heading(QVBoxLayout *layout, QWidget *owner, const QString &text) {
    auto *row = new QHBoxLayout;
    row->setSpacing(12);
    row->addWidget(new UpdateMark(owner), 0, Qt::AlignVCenter);
    auto *title = line(text, "updateTitle");
    auto font = title->font();
    font.setWeight(QFont::Bold);
    if (font.pointSizeF() > 0) font.setPointSizeF(font.pointSizeF() * 1.3);
    else font.setPixelSize(qRound(font.pixelSize() * 1.3));
    title->setFont(font);
    row->addWidget(title, 1);
    layout->addLayout(row);
    return title;
}

QSize dialogLimit(QWidget *owner) {
    // Dock may be just one row high. Its modal dialogs need their own space.
    auto size = owner->size().expandedTo(QSize(425,350));
    if (owner->height() < 320) size.setHeight(600);
    return size.boundedTo(owner->screen()->availableGeometry().size()) - QSize(24, 48);
}

class OfflineNotes final : public QTextBrowser {
public:
    // Even an image or link in signed Markdown must not cause a file read or network request.
    QVariant loadResource(int, const QUrl &) override { return {}; }
};

}

UpdateDialog::UpdateDialog(QWidget *parent) : AeroDialog(parent) {
    setObjectName("vocumUpdates");
    setWindowTitle("Vocum updates");
    setModal(true);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(12);
    layout->setSizeConstraint(QLayout::SetNoConstraint);
    title = heading(layout, this, {});
    scroll_ = new QScrollArea;
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setWidgetResizable(true);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *content = new QWidget;
    auto *body = new QVBoxLayout(content);
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(12);
    body->setAlignment(Qt::AlignTop);
    detail = line({});
    detail->setObjectName("status");
    body->addWidget(detail);
    versions = new QComboBox;
    versions->setObjectName("updateVersions");
    versions->setAccessibleName("Verified Vocum versions");
    versions->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    versions->setMaxVisibleItems(12);
    versions->setIconSize({16, 16});
    versions->setModel(new QStandardItemModel(versions));
    styleChoices(versions);
    body->addWidget(versions);
    pickerWarning = line({}, "updateWarning");
    body->addWidget(pickerWarning);
    pickerNote = line({});
    body->addWidget(pickerNote);
    legacy = new QCheckBox("Switch this AppImage to x86-64-v3");
    legacy->setObjectName("useLegacyV3");
    body->addWidget(legacy);
    refresh = action("Refresh", "refreshVersions");
    body->addWidget(refresh);
    progress = new QProgressBar;
    progress->setAccessibleName("Update download");
    progress->setRange(0, 100);
    progress->setTextVisible(false);
    progress->setFixedHeight(7);
    body->addWidget(progress);
    resume = new QCheckBox("Resume filtering after restart");
    resume->setObjectName("resumeFilter");
    body->addWidget(resume);

    auto *card = new QFrame;
    preferences = card;
    card->setObjectName("card");
    auto *options = new QVBoxLayout(card);
    options->setContentsMargins(14, 10, 14, 10);
    options->setSpacing(8);
    automatic = new QCheckBox("Check and download at startup");
    automatic->setToolTip("Download verified updates automatically. You choose when Vocum restarts.");
    automatic->setObjectName("automaticUpdates");
    options->addWidget(automatic);
    auto *row = new QHBoxLayout;
    auto *caption = new QLabel("Repeat");
    interval = new QComboBox;
    styleChoices(interval);
    interval->setObjectName("updateInterval");
    interval->setAccessibleName("Automatic update schedule");
    caption->setBuddy(interval);
    interval->addItem("Never", 0);
    for (const int hours : {1, 6, 12, 24}) {
        const QString repeat = hours == 1 ? "hour" : QString("%1 hours").arg(hours);
        interval->addItem("Every " + repeat, hours);
    }
    interval->setToolTip("Checks continue in the tray and pause when an update is ready.");
    row->addWidget(caption);
    row->addStretch();
    row->addWidget(interval);
    options->addLayout(row);
    previews = new QCheckBox("Include pre-releases");
    previews->setObjectName("includePrereleases");
    previews->setToolTip("Also check recent releases on GitHub for signed preview builds.");
    options->addWidget(previews);
    body->addWidget(card);
    preferenceError = line("Vocum could not save these preferences. They apply to this session only.");
    preferenceError->hide();
    body->addWidget(preferenceError);
    choose = action("Choose version…", "chooseVersion");
    body->addWidget(choose);
    scroll_->setWidget(content);
    content->setAutoFillBackground(false);
    scroll_->viewport()->setAutoFillBackground(false);
    layout->addWidget(scroll_, 1);

    auto *buttons = new QHBoxLayout;
    dismiss = action("Close", "dismissUpdates");
    check = action("Check for updates", "checkUpdates");
    releases = action("Open releases", "openReleases");
    install = action("Restart && install", "primary");
    install->setAccessibleName("Restart and install");
    prepare = action("Prepare update", "prepareVersion");
    buttons->addStretch();
    for (auto *b : {dismiss, releases, check, install, prepare}) buttons->addWidget(b);
    layout->addLayout(buttons);
    connect(this, &QDialog::finished, this, [this] { resume->setChecked(false); });
}

void UpdateDialog::setVersions(const QList<VersionChoice> &choices) {
    const auto previous = versions->currentData().toJsonObject();
    const QSignalBlocker guard(versions);
    const QSignalBlocker reset(legacy);
    versions->clear();
    auto *model = static_cast<QStandardItemModel *>(versions->model());
    QList<VersionChoice> stable, early;
    for (const auto &choice : choices)
        (choice.offer["prerelease"].toBool() ? early : stable).append(choice);
    int selected = -1;
    for (bool preview : {false, true}) {
        const auto &group = preview ? early : stable;
        if (group.isEmpty()) continue;
        if (!stable.isEmpty() && !early.isEmpty()) {
            auto *heading = new QStandardItem(preview ? "Pre-releases" : "Stable releases");
            heading->setFlags(Qt::NoItemFlags);
            auto bold = versions->font();
            bold.setBold(true);
            heading->setFont(bold);
            model->appendRow(heading);
        }
        for (const auto &[name, offer, stamp] : group) {
            const auto local = QDateTime::fromString(stamp, Qt::ISODate).toLocalTime();
            const auto date = local.isValid() ? QLocale::c().toString(local.date(), "d MMM yyyy")
                                              : QString("Date unavailable");
            auto caption = name;
            if (offer["legacy_v3"].toBool()) caption += "  ·  v3";
            if (offer["latest"].toBool()) caption += "  ·  Latest stable";
            else if (!preview) caption += "  ·  Stable";
            else if (stable.isEmpty()) caption += "  ·  Pre-release";
            const int row = versions->count();
            const auto icon = glyph(preview ? Glyph::Layers : Glyph::Shield, currentStyle().hotInk, 16);
            versions->addItem(icon, caption + "  ·  " + date, offer);
            const QString info = (preview && !stable.isEmpty() ? "Pre-release " : "") + caption + "  ·  " + date +
                (local.isValid() ? " at " + local.toString("HH:mm") + " (local time)" : QString());
            versions->setItemData(row, info, Qt::AccessibleTextRole);
            versions->setItemData(row, info, Qt::ToolTipRole);
            if (selected < 0 || offer == previous) selected = row;
        }
    }
    versions->setCurrentIndex(selected);
    legacy->setChecked(false);
}

void UpdateDialog::reject() {
    if (!installing) QDialog::reject();
}

void UpdateDialog::fit() {
    ensurePolished();
    const QSize limit = dialogLimit(parentWidget());
    const int width = qMin(limit.width(), 485);
    const int room = width - 40 - style()->pixelMetric(QStyle::PM_ScrollBarExtent);
    const auto wrap = [](QCheckBox *box, const QString &text, int available) {
        QString caption = text;
        if (box->fontMetrics().horizontalAdvance(text) + 36 > available) {
            const int gap = caption.indexOf(' ', caption.size() / 2 - 3);
            if (gap > 0) caption[gap] = '\n';
        }
        if (box->text() != caption) box->setText(caption);
    };
    wrap(automatic, "Check and download at startup", room - 34);
    wrap(previews, "Include pre-releases", room - 34);
    wrap(resume, "Resume filtering after restart", room);
    wrap(legacy, "Switch this AppImage to x86-64-v3", room);
    // Account for a scrollbar already present in the preceding state. Its
    // width can change line breaks while Qt is resizing the dialog.
    const int contentHeight = scroll_->widget()->layout()->totalHeightForWidth(room - 2);
    const int height = qMax(scroll_->widget()->minimumSizeHint().height(), contentHeight)
                       + qMax(40, title->heightForWidth(width - 94)) +
                       qMax(dismiss->sizeHint().height(), install->isHidden() ? 0 : install->sizeHint().height()) + 68;
    setFixedSize(width, qMin(limit.height(), qMax(196, height)));
}

void fitResult(QDialog *dialog) {
    const QSize limit = dialogLimit(dialog->parentWidget());
    dialog->setMaximumSize(limit);
    dialog->resize(QSize(510, 446).boundedTo(limit));
}

QDialog *updateResult(QWidget *parent, const QString &version, const QString &result) {
    auto *dialog = new AeroDialog(parent);
    dialog->setObjectName("updateConfirmation");
    dialog->setWindowTitle("Vocum update");
    dialog->setModal(true);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    auto *layout = new QVBoxLayout(dialog);
    layout->setSizeConstraint(QLayout::SetNoConstraint);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(12);
    const bool installed = result == "updated";
    heading(layout, dialog, installed ? "Vocum " + version + " installed" : "Update could not start");
    if (installed) {
        layout->addWidget(line("What’s new", "field"));
        auto *notes = new OfflineNotes;
        notes->setObjectName("updateNotes");
        notes->setAccessibleName("Release notes for Vocum " + version);
        notes->setOpenLinks(false);
        notes->setOpenExternalLinks(false);
        notes->setTextInteractionFlags(Qt::TextSelectableByKeyboard | Qt::TextSelectableByMouse);
        notes->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        notes->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        notes->setFrameShape(QFrame::NoFrame);
        notes->document()->setDocumentMargin(12);
        QFile file(QCoreApplication::applicationDirPath() + "/../updates/changes.md");
        if (file.open(QIODevice::ReadOnly) && file.size() > 0 && file.size() <= 65536)
            notes->document()->setMarkdown(QString::fromUtf8(file.readAll()),
                QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub) | QTextDocument::MarkdownNoHTML);
        else
            notes->setPlainText("The update succeeded. Release notes are unavailable for this build.");
        notes->moveCursor(QTextCursor::Start);
        notes->verticalScrollBar()->setValue(0);
        layout->addWidget(notes, 1);
    } else {
        layout->addWidget(line("Vocum " + version + " is running again. " +
            (result == "restored" ? "Your previous AppImage was restored. This build won’t be retried."
                                  : "The original AppImage is unchanged.")), 1);
    }
    auto *close = action("Close", "closeConfirmation");
    QObject::connect(close, &QPushButton::clicked, dialog, &QDialog::accept);
    layout->addWidget(close, 0, Qt::AlignRight);
    close->setFocus();
    fitResult(dialog);
    return dialog;
}

}
