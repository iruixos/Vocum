#include "update_view.hpp"
#include <QDateTime>
#include "aero.hpp"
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
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStandardItemModel>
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
    setToolTip(percent >= 0 ? downloading : ready_ ? "Vocum " + available + " is ready to install" : "Open Settings → Updates");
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
    button->setCursor(Qt::PointingHandCursor);
    button->setAutoDefault(false);
    button->setDefault(false);
    return button;
}

// The update page follows live theme and highlight previews.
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

class OfflineNotes final : public QTextBrowser {
public:
    // Even an image or link in signed Markdown must not cause a file read or network request.
    QVariant loadResource(int, const QUrl &) override { return {}; }
};

}

UpdateView::UpdateView(QWidget *parent) : QWidget(parent) {
    setObjectName("updateView");
    hide();
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(14);
    auto *status = new QFrame;
    status->setObjectName("card");
    layout->addWidget(status);
    auto *body = new QVBoxLayout(status);
    body->setContentsMargins(16, 14, 16, 14);
    body->setSpacing(12);
    title = heading(body, status, {});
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
    progress = new QProgressBar;
    progress->setAccessibleName("Update download");
    progress->setRange(0, 100);
    progress->setTextVisible(false);
    progress->setFixedHeight(7);
    body->addWidget(progress);
    resume = new QCheckBox("Resume filtering after restart");
    resume->setObjectName("resumeFilter");
    body->addWidget(resume);

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(10);
    back = action("Back", "backToUpdates");
    choose = action("Choose version…", "chooseVersion");
    check = action("Check for updates", "checkUpdates");
    releases = action("Open releases", "openReleases");
    later = action("Later", "deferUpdate");
    install = action("Restart && install", "installUpdate");
    prepare = action("Prepare update", "prepareVersion");
    buttons->addWidget(back);
    buttons->addWidget(choose);
    buttons->addStretch();
    for (auto *button : {refresh, check, later, install, prepare}) buttons->addWidget(button);
    body->addLayout(buttons);
    body->addWidget(releases, 0, Qt::AlignLeft);

    auto *card = new QFrame;
    preferences = card;
    card->setObjectName("card");
    auto *options = new QVBoxLayout(card);
    options->setContentsMargins(16, 14, 16, 14);
    options->setSpacing(8);
    options->addWidget(line("Update preferences", "section"));
    automatic = new QCheckBox("Check and download at startup");
    automatic->setToolTip("Download verified updates automatically. You choose when Vocum restarts.");
    automatic->setObjectName("automaticUpdates");
    options->addWidget(automatic);
    auto *row = new QHBoxLayout;
    auto *caption = new QLabel("Repeat after startup");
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
    hold = new QCheckBox("Keep this version");
    hold->setObjectName("keepVersion");
    hold->setToolTip("Pause routine updates for this copy in both applications. Choose version remains available.");
    hold->hide();
    options->addWidget(hold);
    pause = new QComboBox;
    pause->setObjectName("pauseChecks");
    pause->setAccessibleName("Pause scheduled checks in Verity");
    pause->setToolTip("Pauses scheduled checks and reminders. A manual check does not end the pause.");
    pause->hide();
    options->addWidget(pause);
    options->addWidget(line("Manual checks use this selection right away. Save settings to keep it. "
                            "Vocum verifies each download and waits for you to restart."));
    layout->addWidget(card);
    for (auto *box : {automatic, previews, legacy, resume}) box->setCursor(Qt::PointingHandCursor);
}

void UpdateView::setVersions(const QList<VersionChoice> &choices) {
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
            versions->addItem(caption + "  ·  " + date, offer);
            const QString info = (preview && !stable.isEmpty() ? "Pre-release " : "") + caption + "  ·  " + date +
                (local.isValid() ? " at " + local.toString("HH:mm") + " (local time)" : QString());
            versions->setItemData(row, info, Qt::AccessibleTextRole);
            versions->setItemData(row, info, Qt::ToolTipRole);
            if (selected < 0 || offer == previous) selected = row;
        }
    }
    versions->setCurrentIndex(selected);
    legacy->setChecked(false);
    refreshIcons();
}

void UpdateView::refreshIcons() {
    const auto stable = glyph(Glyph::Shield, currentStyle().hotInk, 16);
    const auto preview = glyph(Glyph::Layers, currentStyle().hotInk, 16);
    for (int row = 0; row < versions->count(); ++row) {
        const auto item = versions->itemData(row).toJsonObject();
        if (!item.isEmpty()) versions->setItemIcon(row, item["prerelease"].toBool() ? preview : stable);
    }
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
    OfflineNotes *notes = nullptr;
    const bool installed = result == "updated";
    heading(layout, dialog, installed ? "Vocum " + version + " installed" : "Update could not start");
    if (installed) {
        layout->addWidget(line("What’s new", "field"));
        notes = new OfflineNotes;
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
    // Size for the wrapped notes, up to the room in Settings. Long notes
    // scroll independently, keeping the title and Close button accessible.
    dialog->ensurePolished();
    const QSize limit = parent->size().boundedTo(parent->screen()->availableGeometry().size() - QSize(24, 60));
    const int width = qMin(limit.width(), 552);
    int height = layout->totalHeightForWidth(width);
    if (notes) {
        // Measure the polished viewport with room for the scrollbar. At
        // fractional scales even a small change in width can wrap a list
        // item onto another line and leave the dialog needlessly short.
        dialog->resize(width, limit.height());
        layout->activate();
        const auto viewport = notes->maximumViewportSize();
        const int scrollbar = notes->verticalScrollBar()->sizeHint().width();
        notes->document()->setTextWidth(qMax(1, viewport.width() - scrollbar));
        const int content = qCeil(notes->document()->size().height()) + 4;
        height = limit.height() - viewport.height() + qMax(notes->minimumSizeHint().height(), content);
    }
    dialog->resize(width, qMin(limit.height(), height));
    return dialog;
}

}

namespace vocum {

void UpdateView::updatePause(const QJsonObject &policy) {
    pause->clear();
    pause->setVisible(policy.contains("generation"));
    if (!policy.contains("generation")) return;
    const auto now = QDateTime::currentSecsSinceEpoch();
    auto label = [now](qint64 value) -> QString {
        if (value == 1) return "Paused until resumed";
        if (value <= now) return {};
        return "Paused until " + QDateTime::fromSecsSinceEpoch(value).toString("dd MMM yyyy hh:mm");
    };
    const auto current = label(policy["pause_until"].toInteger());
    const auto global = label(policy["pause_all"].toInteger());
    pause->addItem(current.isEmpty() ? "Pause checks…" : current, "keep");
    if (!current.isEmpty()) pause->addItem("Resume checks", "resume");
    pause->addItem("6 hours", "6h");
    pause->addItem("12 hours", "12h");
    pause->addItem("1 day", "day");
    pause->addItem("1 week", "week");
    pause->addItem("2 weeks", "fortnight");
    pause->addItem("1 month", "month");
    pause->addItem("Indefinitely", "indefinite");
    if (!global.isEmpty()) {
        pause->setItemText(0, "All apps · " + global);
        pause->setToolTip("Verity paused all apps. The individual pause is preserved. Resume all in Verity.");
    } else pause->setToolTip("A manual check does not end the pause.");
    pause->setMinimumContentsLength(16);
    pause->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
}
}
