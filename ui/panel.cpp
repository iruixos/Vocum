#include "identity.hpp"
#include "panel.hpp"
#include "aero.hpp"
#include "art.hpp"
#include "instruments.hpp"
#include "brandcredit.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFontDatabase>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QTextDocument>
#include <QMouseEvent>
#include <QPainterPath>
#include <QPushButton>
#include <QSlider>
#include <QStyleHints>
#include <QVBoxLayout>
#include <QtMath>
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
#include <QAccessibilityHints>
#endif
#include <algorithm>
#include <cmath>
#include <limits>

namespace vocum {
namespace {

QFont sized(QFont font, int pixels, QFont::Weight weight = QFont::Normal) {
    font.setPixelSize(pixels);
    font.setWeight(weight);
    return font;
}

QPointF radial(qreal angle, qreal radius) {
    const auto a = qDegreesToRadians(angle);
    return {radius * std::sin(a), -radius * std::cos(a)};
}

// Keep native slider accessibility, keyboard, focus and wheel behaviour in
// both layouts. The knob and straight slider share the same value and signals.
class Suppression final : public QSlider {
  public:
    Suppression() : QSlider(Qt::Horizontal) {
        setObjectName("suppression");
        setAccessibleName("Noise suppression percentage");
        setRange(0, 100);
        setPageStep(10);
        setFocusPolicy(Qt::StrongFocus);
    }

    void setDock(bool dock) {
        dock_ = dock;
        setCursor(dock ? Qt::ArrowCursor : Qt::OpenHandCursor);
        setToolTip(dock ? "Adjust suppression. Double-click to reset to 85%."
                        : "Turn the ring or drag up and down. Double-click to reset to 85%.");
        setSizePolicy(QSizePolicy::Expanding, dock ? QSizePolicy::Fixed : QSizePolicy::Expanding);
        updateGeometry();
        update();
    }

    void setEnvelope(double value) {
        if (envelope_ == value || (value > 0 && qAbs(envelope_ - value) < .01)) return;
        envelope_ = value;
        if (!dock_) update();
    }
    QSize sizeHint() const override { return dock_ ? QSize(190, 22) : QSize(438, 254); }
    QSize minimumSizeHint() const override { return dock_ ? QSize(110, 22) : QSize(260, 191); }

  protected:
    void paintEvent(QPaintEvent *event) override {
        if (dock_) return QSlider::paintEvent(event);
        QPainter p(this);
        const auto &s = currentStyle();
        const auto &c = s.colors;
        p.setRenderHint(QPainter::Antialiasing);
        const auto size = scale();
        const auto midpoint = center();
        const auto angle = -136. + 2.72 * value();
        const auto cap = s.developer() ? Qt::FlatCap : Qt::RoundCap;
        const int inset = s.id == Theme::Aero ? 9 : 0;
        paintSound(p, QRectF(inset, midpoint.y() - 116 * size, width() - 2 * inset, 232 * size), s, true, envelope_);
        p.translate(midpoint);
        p.scale(size, size);

        const bool aero = s.id == Theme::Aero;
        if (aero) {
            paintAeroLens(p, hasFocus());
        } else if (s.instrument()) {
            paintInstrumentFace(p, s, hasFocus(), envelope_);
        } else if (s.developer() || s.id == Theme::Skyline) {
            p.setPen(Qt::NoPen);
            p.setBrush(s.page);
            p.drawEllipse(QPointF(), 125, 125);
        } else {
            QRadialGradient shield(0, 0, 149);
            shield.setColorAt(.67, s.page);
            shield.setColorAt(1, Qt::transparent);
            p.setPen(Qt::NoPen);
            p.setBrush(shield);
            p.drawEllipse(QPointF(), 149, 149);
        }
        // The front plate masks the centre of the wave, including the 0–100 gap.
        if (s.developer()) {
            p.setPen(Qt::NoPen);
            p.setBrush(s.line);
            p.drawEllipse(QPointF(4, 4), 92, 92);
            p.setBrush(s.surface);
        } else if (!aero && !s.instrument()) {
            QRadialGradient disc(-7, -91, 193);
            disc.setColorAt(0, s.raised);
            disc.setColorAt(1, s.page);
            p.setBrush(disc);
        }
        if (!aero && !s.instrument()) {
            p.setPen(QPen(hasFocus() ? c.focus : s.line, hasFocus() ? 2. : s.developer() ? 4. : .8));
            p.drawEllipse(QPointF(), 90, 90);
        }
        for (int i = 0; i <= 60; ++i) {
            const double a = -136. + i * 272. / 60.;
            QColor ink = a <= angle ? c.meterLabel : s.softLine;
            if (aero) ink = a <= angle ? QColor("#f2feff") : QColor("#87cbdf");
            if (i % 5 && !s.developer()) ink.setAlphaF(.62);
            p.setPen(QPen(ink, i % 5 ? 1.3 : 1.9, Qt::SolidLine, cap));
            p.drawLine(radial(a, 111), radial(a, i % 5 ? 116 : 121));
        }
        const QRectF track(-100, -100, 200, 200);
        p.setBrush(Qt::NoBrush);
        if (s.id == Theme::Singularity || s.id == Theme::Mastering) {
            paintSegmentedArc(p, s, value());
        } else {
            p.setPen(QPen(aero ? QColor("#49758e") : c.meterEmpty, 7, Qt::SolidLine, cap));
            p.drawArc(track, 226 * 16, -272 * 16);
            if (value()) {
                p.setPen(QPen(ramp(track, aero ? c.brand : c.filteredMeter), 7, Qt::SolidLine, cap));
                p.drawArc(track, 226 * 16, qRound(-2.72 * value() * 16));
            }
        }
        const auto handle = radial(angle, 100);
        p.setBrush(aero ? QColor(Qt::white) : c.ink);
        p.setPen(QPen(aero ? QColor("#074871") : s.developer() ? s.line : s.page, 2.7));
        if (s.developer())
            diamond(p, handle, 10);
        else
            p.drawEllipse(handle, 7.5, 7.5);
        glyph(Glyph::Waveform, aero ? QColor(Qt::white) : s.hotInk, 24).paint(&p, QRect(-12, -56, 24, 24));
        p.setPen(aero ? QColor(Qt::white) : c.ink);
        const QString number = QString::number(value());
        QFont digits = sized(font(), value() == 100 ? 49 : 56, QFont::Medium);
        digits.setLetterSpacing(QFont::AbsoluteSpacing, -2.);
        const auto unit = sized(font(), 24);
        const auto n = QFontMetricsF(digits).horizontalAdvance(number) + 2;
        const auto left = -(n + QFontMetricsF(unit).horizontalAdvance("%")) * .5;
        p.setFont(digits);
        p.drawText(QPointF(left, 23), number);
        p.setFont(unit);
        p.drawText(QPointF(left + n, 23), "%");
        p.setPen(aero ? QColor(Qt::white) : c.muted);
        p.setFont(sized(font(), 13));
        p.drawText(QRectF(-82, 36, 164, 22), Qt::AlignCenter, "Suppression");
        p.setFont(sized(font(), 11));
        p.drawText(QRectF(-80, aero ? 88 : 83, 32, 18), Qt::AlignCenter, "0");
        p.drawText(QRectF(48, aero ? 88 : 83, 32, 18), Qt::AlignCenter, "100");
    }

    void mousePressEvent(QMouseEvent *e) override {
        if (dock_) return QSlider::mousePressEvent(e);
        if (e->button() != Qt::LeftButton) return e->ignore();
        anchor_ = e->position();
        const auto r = QLineF(anchor_, center()).length() / scale();
        if (r > 130) return e->ignore();
        relative_ = r < 87;
        initial_ = value();
        setSliderDown(true);
        setCursor(Qt::ClosedHandCursor);
        turn(anchor_);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if (dock_) return QSlider::mouseMoveEvent(e);
        if (isSliderDown()) turn(e->position());
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if (dock_) return QSlider::mouseReleaseEvent(e);
        if (e->button() == Qt::LeftButton) {
            setSliderDown(false);
            setCursor(Qt::OpenHandCursor);
        }
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton) setValue(85);
    }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->modifiers() == Qt::ShiftModifier) {
            if (e->key() == Qt::Key_Right || e->key() == Qt::Key_Up) return setValue(value() + 5);
            if (e->key() == Qt::Key_Left || e->key() == Qt::Key_Down) return setValue(value() - 5);
        }
        QSlider::keyPressEvent(e);
    }

  private:
    qreal scale() const { return std::min({width() / 270., height() / 244., 1.55}); }
    QPointF center() const { return {width() * .5, height() * .5 + 11 * scale()}; }
    void turn(QPointF pos) {
        if (relative_) {
            const auto delta = pos - anchor_;
            setValue(qRound(initial_ + (delta.x() * .5 - delta.y()) * .55));
        } else {
            const auto v = pos - center();
            const auto angle = qRadiansToDegrees(std::atan2(v.x(), -v.y()));
            if (std::abs(angle) < 165) setValue(qRound((std::clamp(angle, -136., 136.) + 136.) / 2.72));
        }
    }
    QPointF anchor_;
    int initial_ = 0;
    double envelope_ = 0;
    bool dock_ = false, relative_ = false;
};

void controlBox(QPainter &p, QRectF r, bool hovered, bool focus, bool selected = false) {
    const auto &s = currentStyle();
    if (s.id == Theme::Aero) return paintAeroButton(p, r, hovered, focus, selected);
    const auto radius = s.radius();
    if (s.developer()) {
        p.setPen(Qt::NoPen);
        p.setBrush(s.line);
        p.drawRect(r.translated(3, 3));
    }
    p.setBrush(selected ? s.selection : hovered ? s.raised : s.surface);
    p.setPen(QPen(focus                        ? s.colors.focus
                  : selected && !s.developer() ? s.hotInk
                                               : s.line,
                  s.developer() ? 3.
                  : focus       ? 2.
                                : 1.));
    p.drawRoundedRect(r, radius, radius);
}

class DeviceChoice final : public QComboBox {
  public:
    explicit DeviceChoice(bool mic) : mic_(mic) {
        styleChoices(this);
        setObjectName(mic ? "inputMicrophone" : "noiseFilter");
        setAccessibleName(mic ? "Input microphone" : "Noise filter");
        setProperty("painted", true);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        setSizeAdjustPolicy(AdjustToMinimumContentsLengthWithIcon);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
    }
    void setDock(bool dock) {
        dock_ = dock;
        updateGeometry();
        update();
    }
    QSize sizeHint() const override { return {145, qMax(dock_ ? 34 : 42, fontMetrics().height() + 20)}; }
    QSize minimumSizeHint() const override { return {94, sizeHint().height()}; }

  protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto &s = currentStyle();
        const bool locked = !isEnabled() && currentIndex() >= 0;
        const bool compact = dock_ && !s.developer();
        const int pad = s.developer() ? 6 : 2;
        const QRect face = rect().adjusted(2, 2, -pad, -pad);
        const auto y = face.center().y();
        if (!compact || s.instrument() || (isEnabled() && (underMouse() || hasFocus())))
            controlBox(p, face, isEnabled() && underMouse(), hasFocus());
        auto text = currentIndex() < 0 ? placeholderText() : currentText();
        auto f = font();
        if (dock_ && mic_) f = sized(f, qMax(16, fontMetrics().height() - 3), QFont::Medium);
        p.setFont(f);
        const QFontMetrics fm(f);
        int x = compact && !s.instrument() ? 3 : 11;
        const int edge = x;
        if (!compact && (mic_ || fm.horizontalAdvance(text) + 26 <= face.right() - edge - 20 - x)) {
            glyph(mic_ ? Glyph::Mic : Glyph::Waveform, s.hotInk).paint(&p, QRect(x, y - 9, 18, 18));
            x += 26;
        }
        const auto ink = currentIndex() < 0 ? s.colors.muted : s.colors.ink;
        p.setPen(ink);
        const auto box = QRect(x, 0, face.right() - edge - 20 - x, face.height() + 4);
        p.drawText(box, Qt::AlignVCenter | (compact && !mic_ ? Qt::AlignHCenter : Qt::AlignLeft),
                   fm.elidedText(text, Qt::ElideRight, box.width()));
        glyph(locked ? Glyph::Lock : Glyph::Down, s.colors.muted, 16)
            .paint(&p, QRect(face.right() - edge - 14, y - 7, 15, 15));
    }

  private:
    const bool mic_;
    bool dock_ = false;
};

class AudioToggle final : public QCheckBox {
  public:
    explicit AudioToggle(bool echo) : echo_(echo) {
        setObjectName(echo ? "echoCancellation" : "monitorOutput");
        setAccessibleName(echo ? "Cancel speaker echo" : "Listen to filtered microphone");
        setToolTip(echo ? "Cancel sound from computer speakers. Pauses while listening."
                        : "Listen to the filtered microphone. Use headphones to avoid feedback.");
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::PointingHandCursor);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    }
    void setDock(bool dock) {
        dock_ = dock;
        updateGeometry();
        update();
    }
    QSize sizeHint() const override {
        const auto fm = fontMetrics();
        const auto w = echo_   ? qMax(fm.horizontalAdvance("Speaker echo  Off") + 67,
                                      fm.horizontalAdvance("Paused while listening") + 37)
                       : dock_ ? 43
                               : qMax(fm.horizontalAdvance("Raw input"), fm.horizontalAdvance("Listening")) + 55;
        return {w, qMax(43, fm.height() * 2 + 7)};
    }
    QSize minimumSizeHint() const override { return sizeHint(); }

  protected:
    bool hitButton(const QPoint &pos) const override { return rect().contains(pos); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto &s = currentStyle();
        const auto &c = s.colors;
        const bool checked = isChecked(), dev = s.developer();
        const int y = height() / 2;
        if (!echo_) {
            const int pad = dev ? 6 : 2;
            controlBox(p, rect().adjusted(2, 2, -pad, -pad), underMouse() && isEnabled(), hasFocus(), checked);
            const auto ink = checked && dev ? s.buttonInk() : isEnabled() ? c.ink : c.muted;
            p.setPen(ink);
            const auto x = dock_ ? (width() - 20) / 2 : 13;
            glyph(Glyph::Listen, ink).paint(&p, QRect(x, y - 10, 20, 20));
            if (!dock_)
                p.drawText(rect().adjusted(37, 0, -6, 0), Qt::AlignCenter, checked ? accessibleDescription() : "Listen");
            return;
        }
        const int center = !isEnabled() && checked ? y - 9 : y;
        const auto ink = checked ? s.hotInk : c.meterLabel;
        glyph(Glyph::Echo, ink).paint(&p, QRect(2, center - 10, 19, 20));
        p.setPen(ink);
        const auto label = QStringLiteral("Speaker echo");
        p.drawText(QRect(27, center - 14, width() - 27, 28), Qt::AlignVCenter, label);
        int x = 36 + fontMetrics().horizontalAdvance(label);
        const QString state = checked ? "On" : "Off";
        if (isEnabled() || !checked) {
            p.setPen(checked ? s.hotInk : c.muted);
            p.drawText(QRect(x, center - 14, 35, 28), Qt::AlignVCenter, state);
            x += fontMetrics().horizontalAdvance(state) + 8;
        }
        if (!isEnabled()) {
            glyph(Glyph::Lock, c.muted, 15).paint(&p, QRect(x, center - 7, 15, 15));
            if (checked) {
                p.setPen(c.muted);
                p.setFont(sized(font(), qMax(11, fontMetrics().height() - 5)));
                p.drawText(QRect(27, center + 8, width() - 27, 22), Qt::AlignVCenter, accessibleDescription());
            }
        } else {
            p.setPen(QPen(underMouse() ? c.focus : s.line, 1));
            p.setBrush(checked ? s.selection : s.raised);
            p.drawRoundedRect(QRectF(x, center - 8, 30, 16), s.radius(8), s.radius(8));
            p.setPen(Qt::NoPen);
            p.setBrush(checked && dev ? s.buttonInk() : c.ink);
            p.drawRoundedRect(QRectF(x + (checked ? 16 : 2), center - 6, 12, 12), s.radius(6), s.radius(6));
        }
        if (hasFocus()) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(c.focus, 1.5));
            p.drawRoundedRect(rect().adjusted(1, 1, -1, -1), s.radius(), s.radius());
        }
    }

  private:
    const bool echo_;
    bool dock_ = false;
};

QPushButton *tool(const char *id, const QString &title) {
    auto *button = new QPushButton;
    button->setObjectName(id);
    button->setAccessibleName(title);
    button->setToolTip(title);
    button->setProperty("flatTool", true);
    button->setFixedSize(35, 35);
    button->setIconSize(QSize(21, 21));
    button->setCursor(Qt::PointingHandCursor);
    return button;
}

class RouteLabel final : public QLabel {
  public:
    RouteLabel(const QString &name, Glyph icon) : QLabel(name), icon_(icon) {
        setObjectName("muted");
        setContentsMargins(25, 0, 0, 0);
        setMinimumHeight(23);
    }

  protected:
    void paintEvent(QPaintEvent *e) override {
        QLabel::paintEvent(e);
        QPainter p(this);
        const auto &s = currentStyle();
        glyph(icon_, icon_ == Glyph::Mic ? s.hotInk : s.colors.focus)
            .paint(&p, QRect(0, (height() - 19) / 2, 19, 19));
    }

  private:
    const Glyph icon_;
};

QLabel *caption(const QString &name) {
    auto *label = new QLabel(name);
    label->setObjectName("muted");
    label->setTextFormat(Qt::PlainText);
    return label;
}

QFrame *rule() {
    auto *frame = new QFrame;
    frame->setObjectName("rule");
    frame->setFixedHeight(1);
    return frame;
}
} // namespace

class Identity final : public QWidget {
  public:
    Identity() { setAccessibleName(appTitle()); }
    void setDock(bool dock, bool narrow) {
        dock_ = dock;
        narrow_ = narrow;
        setSizePolicy(dock ? QSizePolicy::Fixed : QSizePolicy::Expanding, QSizePolicy::Fixed);
        updateGeometry();
        update();
    }
    void setState(const QString &text, bool running, const QString &info) {
        text_ = text;
        running_ = running;
        setAccessibleDescription(text + ". " + info);
        setToolTip(info);
        update();
    }
    QSize sizeHint() const override {
        const QFontMetrics fm(sized(font(), dock_ ? 19 : 22, QFont::Bold));
        if (narrow_) return {qMax(fm.horizontalAdvance("Vocum") + 52, 126), 52};
        return {qMax(fm.horizontalAdvance("Vocum") + (dock_ ? 69 : 175), dock_ ? 149 : 235), dock_ ? 52 : 39};
    }
    QSize minimumSizeHint() const override { return {dock_ ? sizeHint().width() : 218, sizeHint().height()}; }

  protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto &s = currentStyle();
        const auto &c = s.colors;
        const auto y = dock_ ? 16 : height() / 2;
        const auto w = dock_ ? 38 : 43;
        paintMark(p, QRectF(0, y - 15, w, 30), s);
        QFont heading = sized(font(), dock_ ? 19 : 22, QFont::Bold);
        heading.setLetterSpacing(QFont::AbsoluteSpacing, -.6);
        p.setFont(heading);
        p.setPen(c.ink);
        p.drawText(QRect(w + 8, y - 17, width() - w - 8, 34), Qt::AlignVCenter, "Vocum");
        const int edge = w + 8 + p.fontMetrics().horizontalAdvance("Vocum") + 15;
        p.setPen(QPen(s.softLine, s.developer() ? 2 : 1));
        if (dock_ && !narrow_)
            p.drawLine(width() - 1, 10, width() - 1, height() - 10);
        else if (!dock_)
            p.drawLine(edge, y - 10, edge, y + 10);
        const auto left = dock_ ? w + 11 : edge + 18;
        const auto cy = dock_ ? 41 : y;
        const auto ink = text_ == "Muted" || text_ == "Muting" || text_ == "Attention" ?
                         s.warning : running_ ? s.good() : c.muted;
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        if (s.developer())
            diamond(p, QPointF(left, cy), 4.5);
        else
            p.drawEllipse(QPointF(left, cy), 3.5, 3.5);
        p.setFont(sized(font(), dock_ ? 12 : 13, QFont::Medium));
        p.setPen(ink);
        p.drawText(QRect(left + 10, cy - 13, width() - left - 10, 26), Qt::AlignVCenter, text_);
    }

  private:
    QString text_;
    bool dock_ = false, running_ = false, narrow_ = false;
};

class SignalArt final : public QWidget {
  public:
    SignalArt() { setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding); }
    void setNarrow(bool narrow) { narrow_ = narrow; }
    QSize sizeHint() const override { return {246, 98}; }
    QSize minimumSizeHint() const override { return {110, 78}; }
    void setEnvelope(double level) {
        if (envelope_ == level) return;
        envelope_ = level;
        update();
    }

  protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        const auto &s = currentStyle();
        const qreal h = qMin<qreal>(height(), width() * .52);
        if (!s.instrument() || narrow_) {
            paintSound(p, QRectF(0, (height() - h) * .5, width(), h), s, false, envelope_);
        } else if (envelope_ > 0) {
            // The wide Dock's stationary art spans the panel behind this widget.
            QRadialGradient glow(rect().center(), h * .5);
            auto bright = s.colors.brand.front();
            bright.setAlpha(qRound(92 * envelope_));
            glow.setColorAt(0, bright);
            glow.setColorAt(1, Qt::transparent);
            p.fillRect(rect(), glow);
        }
        const qreal w = std::min({width() * .49, height() * 1.3, 136.});
        paintMark(p, QRectF((width() - w) * .5, (height() - w * .66) * .5, w, w * .66), s);
    }

  private:
    bool narrow_ = false;
    double envelope_ = 0;
};

class Level final : public QWidget {
  public:
    Level(bool filtered, bool mini = false) : filtered_(filtered), mini_(mini) {
        setAccessibleName(QString(filtered ? "Filtered" : "Input") + " peak in dBFS");
        setAccessibleDescription(value_ + " dBFS");
        setToolTip(filtered ? "Peak sent to Vocum Microphone after processing, in dBFS. −∞ means digital silence."
                            : "Raw microphone peak before filtering, in dBFS. Compare Filtered to see what calls receive.");
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    void setAppearance(const Appearance &look) {
        dock_ = look.dock;
        continuous_ = look.continuous;
        update();
    }
    void setPeak(double peak) {
        const double db = peak > 0 && std::isfinite(peak) ? std::min(20. * std::log10(peak), 0.) : silence;
        if (db == db_) return;
        db_ = db;
        // Keep the bar's 60 dB range, but distinguish quiet output from zero.
        value_ = db_ == silence ? QStringLiteral("−∞")
                 : db_ < -99.  ? QStringLiteral("<-99")
                               : QString::number(db_, 'f', 1);
        setAccessibleDescription(value_ + " dBFS");
        update();
    }
    double fraction() const { return std::clamp((db_ + 60.) / 60., 0., 1.); }
    QSize sizeHint() const override { return {130, qMax(26, fontMetrics().height() + 4)}; }
    QSize minimumSizeHint() const override { return {mini_ ? 54 : 106, sizeHint().height()}; }

  protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto &s = currentStyle();
        const auto &c = s.colors;
        const int left = dock_ ? 0 : fontMetrics().horizontalAdvance("Filtered") + 14;
        if (!dock_) {
            p.setPen(c.meterLabel);
            p.drawText(rect(), Qt::AlignVCenter, filtered_ ? "Filtered" : "Input");
        }
        QFont digits = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        digits.setPixelSize(qMax(12, fontMetrics().height() - 4));
        p.setFont(digits);
        const int right = mini_ ? width() : width() - p.fontMetrics().horizontalAdvance("−60.0") - 13;
        const qreal h = mini_ ? 24 : 9;
        paintMeter(p, QRectF(left, (height() - h) * .5, right - left, h), filtered_, fraction(), continuous_);
        if (!mini_) {
            p.setPen(filtered_ ? c.focus : c.meterValue);
            p.drawText(rect(), Qt::AlignVCenter | Qt::AlignRight, value_);
        }
    }

  private:
    const bool filtered_, mini_;
    bool dock_ = false, continuous_ = false;
    static constexpr double silence = -std::numeric_limits<double>::infinity();
    double db_ = silence;
    QString value_ = QStringLiteral("−∞");
};

Panel::Panel(QWidget *parent) : QWidget(parent) {
    setObjectName("controlPanel");
    identity_ = new Identity;
    signal_ = new SignalArt;
    raw_ = new Level(false);
    filtered_ = new Level(true);
    mini_ = new Level(true, true);
    input = new DeviceChoice(true);
    input->setPlaceholderText("Select microphone");
    model = new DeviceChoice(false);
    model->addItem("Cadence", "cadence");
    model->addItem("Temporal", "temporal");
    model->setToolTip("Cadence works on CPU or NVIDIA CUDA. Temporal requires CUDA.");
    strength = new Suppression;
    percentage_ = caption("85%");
    percentage_->setObjectName("percentage");
    amount_ = caption("Suppression");
    connect(strength, &QSlider::valueChanged, this,
            [this](int v) { percentage_->setText(QString::number(v) + "%"); });
    echo = new AudioToggle(true);
    monitor = new AudioToggle(false);
    start = new QPushButton;
    start->setObjectName("primary");
    start->setCursor(Qt::PointingHandCursor);
    start->setIconSize(QSize(16, 16));
    start->setDefault(true);
    hideButton = tool("hideToTray", "Hide to tray");
    mute = tool("muteMic", "Mute microphone");
    collapse = tool("toggleDock", "Collapse controls");
    settings = tool("openSettings", "Settings");
    refresh = tool("refreshMicrophones", "Refresh microphones");
    vocum_ = new BrandCredit(BrandCredit::Site::Vocum);
    iruixos_ = new BrandCredit(BrandCredit::Site::Iruixos);
    source_ = new RouteLabel("Input microphone", Glyph::Mic);
    destination_ = new RouteLabel("Virtual microphone", Glyph::Output);
    output_ = caption("Vocum Microphone");
    output_->setAccessibleName("Virtual microphone");
    output_->setToolTip("Choose Vocum Microphone in your calling or recording app.");
    status_ = caption({});
    status_->setObjectName("audioIssue");
    status_->setWordWrap(true);
    status_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    status_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    line_ = rule();
    divider_ = rule();
    separator_ = rule();
    separator_->setFixedSize(1, 19);
    // Every control has one owner, even when absent from the compact strip.
    for (QWidget *w : std::initializer_list<QWidget *>{
             identity_, signal_, raw_,         filtered_, mini_,      input,    model,    strength,  percentage_,
             amount_,   echo,    monitor,      start,     hideButton, mute, collapse, settings, refresh, vocum_,
             iruixos_,  source_, destination_, output_,   status_,    line_,    divider_, separator_})
        w->setParent(this);
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
    connect(QApplication::styleHints()->accessibility(), &QAccessibilityHints::motionPreferenceChanged, this,
            [this] { updateMotion(); });
#endif
}

void Panel::setAppearance(const Appearance &look, QWidget *version) {
    const bool rearrange = !version_ || look_.dock != look.dock || look_.compact != look.compact;
    look_ = look;
    version_ = version;
    const auto &s = currentStyle();
    const auto &c = s.colors;
    if (!look.dock) narrow_ = false;
    output_->setFont(look.dock ? sized(font(), qMax(16, fontMetrics().height() - 3), QFont::Medium) : font());
    static_cast<Suppression *>(strength)->setDock(look.dock);
    for (auto *combo : {input, model})
        static_cast<DeviceChoice *>(combo)->setDock(look.dock);
    output_->setFixedHeight(look.dock ? input->sizeHint().height() : 23);
    for (auto *toggle : {monitor, echo})
        static_cast<AudioToggle *>(toggle)->setDock(look.dock);
    for (auto *meter : {raw_, filtered_, mini_})
        meter->setAppearance(look);
    settings->setIcon(glyph(Glyph::Gear, c.meterLabel, 21));
    hideButton->setIcon(glyph(Glyph::Tray, c.meterLabel, 21));
    setMute(mute->property("muted").toBool(), mute->isEnabled());
    refresh->setIcon(glyph(Glyph::Refresh, s.hotInk, 19));
    collapse->setIcon(glyph(look.compact ? Glyph::Down : Glyph::Up, c.meterLabel));
    collapse->setAccessibleName(look.compact ? "Expand controls" : "Collapse controls");
    collapse->setToolTip(collapse->accessibleName());
    for (auto *link : {vocum_, iruixos_})
        link->setTheme(look.theme);
    line_->setFixedHeight(s.developer() || s.id == Theme::Skyline ? 2 : 1);
    divider_->setFixedHeight(line_->height());
    updateAction();
    updateMotion();
    if (rearrange) arrange();
    applyBlocks(window());
    update();
}

bool Panel::fitWidth(int available) {
    if (!look_.dock) return false;
    // Measure the row before it wraps. Leave room for the refresh action
    // and for a vertical scrollbar on displays with limited height.
    if (!narrow_) wideDockMinimum_ = qMax(690, minimumSizeHint().width() + (refresh->isHidden() ? 60 : 15));
    const bool narrow = available < wideDockMinimum_;
    if (narrow_ == narrow) return false;
    narrow_ = narrow;
    arrange();
    return true;
}

void Panel::arrange() {
    // Rebuild only the layout. Reusing the widgets preserves playback,
    // connections and temporary locks when switching with a live filter.
    auto *focus = focusWidget();
    delete layout();
    for (auto *child : findChildren<QWidget *>(Qt::FindDirectChildrenOnly))
        child->hide();
    auto *page = new QVBoxLayout(this);
    page->setSpacing(0);
    page->setContentsMargins(0, 0, 0, 0);
    identity_->setDock(look_.dock, narrow_);
    signal_->setNarrow(narrow_);
    header(page);
    if (look_.dock)
        dock(page);
    else
        orbit(page);
    page->addWidget(status_);
    status_->setContentsMargins(22, 6, 22, 6);
    if (!look_.dock || !look_.compact) footer(page);

    // Qt does not show a previously hidden widget when re-adding it.
    QWidget *previous = nullptr;
    const auto showItems = [&previous](auto &visit, QLayout *group) -> void {
        for (int i = 0; i < group->count(); ++i) {
            auto *item = group->itemAt(i);
            if (auto *w = item->widget()) {
                w->show();
                if (w->focusPolicy() & Qt::TabFocus) {
                    if (previous) QWidget::setTabOrder(previous, w);
                    previous = w;
                }
            } else if (auto *nested = item->layout())
                visit(visit, nested);
        }
    };
    showItems(showItems, page);
    status_->setVisible(!status_->text().isEmpty());
    refresh->setVisible(!status_->text().isEmpty() && refresh->isEnabled());
    hideButton->setEnabled(trayAvailable_);
    page->activate();
    if (focus && focus->isVisible() && focus->isEnabled()) focus->setFocus(Qt::OtherFocusReason);
}

void Panel::header(QVBoxLayout *page) {
    auto *row = new QHBoxLayout;
    const bool dock = look_.dock;
    if (narrow_)
        row->setContentsMargins(14, 8, 14, 0);
    else
        row->setContentsMargins(dock ? 18 : 22, dock ? 15 : 12, dock ? 15 : 17, dock ? 15 : 2);
    row->setSpacing(narrow_ ? 6 : dock ? 10 : 3);
    row->addWidget(identity_, dock ? 0 : 1);
    QHBoxLayout *levels = row;
    if (dock) {
        if (narrow_) {
            row->addStretch();
            levels = new QHBoxLayout;
            levels->setContentsMargins(15, 5, 15, 9);
            levels->setSpacing(18);
        }
        auto *amount = new QVBoxLayout;
        amount->setSpacing(1);
        auto *caption = new QHBoxLayout;
        caption->addWidget(amount_);
        caption->addStretch();
        caption->addWidget(percentage_);
        amount->addStretch();
        amount->addLayout(caption);
        amount->addWidget(strength);
        amount->addStretch();
        levels->addLayout(amount, 2);
        if (!narrow_) levels->addSpacing(7);
        levels->addWidget(mini_, 1);
        if (!narrow_) row->addSpacing(6);
        row->addWidget(monitor);
        row->addWidget(start);
        if (!narrow_) row->addWidget(separator_);
        row->addWidget(collapse);
    } else
        row->addWidget(hideButton);
    levels->addWidget(refresh);
    row->addWidget(mute);
    row->addWidget(settings);
    page->addLayout(row);
    if (narrow_) page->addLayout(levels);
}

void Panel::setMute(bool muted, bool allowed) {
    mute->setEnabled(allowed);
    mute->setProperty("muted", muted);
    const QString title = muted ? "Unmute microphone" : "Mute microphone";
    mute->setAccessibleName(title);
    mute->setToolTip(title + " (Ctrl+Shift+M in Vocum)");
    const auto& s = currentStyle();
    mute->setIcon(glyph(muted ? Glyph::Muted : Glyph::Mic, muted ? s.hotInk : s.colors.meterLabel, 21));
}

void Panel::orbit(QVBoxLayout *page) {
    page->addWidget(strength, 1);
    auto *body = new QVBoxLayout;
    body->setContentsMargins(20, 3, 20, 0);
    body->setSpacing(2);
    auto *selectors = new QHBoxLayout;
    selectors->setSpacing(7);
    selectors->addWidget(input, 8);
    selectors->addWidget(model, 5);
    body->addLayout(selectors);
    body->addSpacing(9);
    body->addWidget(raw_);
    body->addWidget(filtered_);
    body->addSpacing(9);
    body->addWidget(line_);
    body->addSpacing(7);
    auto *controls = new QHBoxLayout;
    controls->addWidget(echo);
    controls->addStretch();
    controls->addWidget(monitor);
    body->addLayout(controls);
    body->addSpacing(8);
    body->addWidget(start);
    page->addLayout(body);
}

void Panel::dock(QVBoxLayout *page) {
    if (look_.compact) return;
    page->addWidget(divider_);
    auto *route = new QBoxLayout(narrow_ ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    const int margin = narrow_ ? 18 : 24;
    route->setContentsMargins(margin, 15, margin, 14);
    route->setSpacing(narrow_ ? 6 : 10);
    const auto device = [&](QLabel *title, QWidget *name, Level *meter) {
        auto *col = new QVBoxLayout;
        col->setSpacing(narrow_ ? 3 : 7);
        col->addStretch();
        col->addWidget(title);
        col->addWidget(name);
        col->addWidget(meter);
        col->addStretch();
        route->addLayout(col, 1);
    };
    device(source_, input, raw_);
    auto *middle = new QVBoxLayout;
    middle->setSpacing(0);
    middle->addStretch();
    middle->addWidget(signal_);
    auto *selector = new QHBoxLayout;
    selector->addStretch(1);
    selector->addWidget(model, narrow_ ? 2 : 4);
    selector->addStretch(1);
    middle->addLayout(selector);
    middle->addStretch();
    route->addLayout(middle, narrow_ ? 0 : 1);
    device(destination_, output_, filtered_);
    page->addLayout(route, 1);
}

void Panel::footer(QVBoxLayout *page) {
    auto *foot = new QVBoxLayout;
    foot->setSpacing(0);
    const int margin = narrow_ ? 9 : 20;
    foot->setContentsMargins(margin, look_.dock ? 0 : 7, margin, look_.dock ? 7 : 9);
    auto *row = new QHBoxLayout;
    row->setSpacing(narrow_ ? 6 : look_.dock ? 16 : 6);
    if (look_.dock) {
        foot->addWidget(line_);
        foot->addSpacing(6);
        row->addWidget(echo);
        row->addStretch();
        if (narrow_) {
            row->addWidget(version_);
            foot->addLayout(row);
            row = new QHBoxLayout;
            row->setSpacing(6);
        } else {
            row->addWidget(hideButton);
            row->addSpacing(1);
        }
    } else {
        auto *route = new QHBoxLayout;
        route->addWidget(output_);
        route->addStretch();
        route->addWidget(version_);
        foot->addLayout(route);
        foot->addSpacing(6);
        foot->addWidget(divider_);
        foot->addSpacing(5);
        row->addStretch();
    }
    row->addWidget(vocum_);
    if (!look_.dock || narrow_) row->addWidget(separator_);
    row->addWidget(iruixos_);
    if (look_.dock && !narrow_)
        row->addWidget(version_);
    else
        row->addStretch();
    if (narrow_) row->addWidget(hideButton);
    foot->addLayout(row);
    page->addLayout(foot);
}

void Panel::updateMotion() {
    motion_ = allowsMotion(*this);
    updateEnvelope();
}

void Panel::setLevels(double inputPeak, double filteredPeak) {
    raw_->setPeak(inputPeak);
    filtered_->setPeak(filteredPeak);
    mini_->setPeak(filteredPeak);
    updateEnvelope();
}

void Panel::updateEnvelope() {
    // Clear both layouts on stop, including while hidden in the tray. The
    // Skyline artwork and Mastering dial don't respond to sound levels.
    const bool animate = motion_ && isVisible() && !window()->isMinimized() && look_.theme != Theme::Skyline;
    const double level = animate ? filtered_->fraction() : 0.;
    static_cast<Suppression *>(strength)->setEnvelope(!look_.dock && look_.theme != Theme::Mastering ? level : 0.);
    signal_->setEnvelope(look_.dock && !look_.compact ? level : 0.);
}

void Panel::setEchoState(const QString &detail) {
    echo->setAccessibleDescription(detail);
    echo->update();
}

void Panel::setState(const QString &state, const QString &action, const QString &info, const QString &issue,
                     bool filtering, bool trayAvailable) {
    identity_->setState(state, filtering, info);
    action_ = action;
    trayAvailable_ = trayAvailable;
    hideButton->setEnabled(trayAvailable);
    hideButton->setToolTip(trayAvailable ? "Hide to tray" : "No system tray available");
    refresh->setVisible(!issue.isEmpty() && refresh->isEnabled());
    status_->setText(issue);
    status_->setVisible(!issue.isEmpty());
    start->setToolTip(info);
    input->setToolTip(input->currentIndex() < 0
                          ? input->placeholderText()
                          : Qt::convertFromPlainText(input->currentText() +
                                                     (input->isEnabled() ? "" : "\nStop filtering or listening to change the microphone.")));
    updateAction();
}

void Panel::updateAction() {
    const auto &s = currentStyle();
    const bool go = action_ == "Start filtering";
    const auto ink = start->isEnabled() ? s.buttonInk() : s.colors.muted;
    start->setText(look_.dock ? action_.section(' ', 0, 0) : action_);
    start->setAccessibleName(action_);
    start->setIcon(glyph(go ? Glyph::Play : Glyph::Stop, ink, 16));
    start->setMinimumHeight(look_.dock ? 39 : 45);
}

QSize Panel::preferredSize(int availableWidth) const {
    const QSize minimum = minimumSizeHint() + QSize(6, 0);
    if (!look_.dock) return QSize(438, 650).expandedTo(minimum);
    QSize base(qMax(808, wideDockMinimum_), look_.compact ? 82 : 301);
    base = base.expandedTo(minimum);
    if (!status_->text().isEmpty())
        base.setHeight(qMax(base.height(), layout()->totalHeightForWidth(qMin(base.width(), availableWidth))));
    return base;
}

void Panel::paintEvent(QPaintEvent *) {
    QPainter p(this);
    const auto &s = currentStyle();
    if (s.id == Theme::Aero) {
        const int top = look_.dock ? (look_.compact ? height() : divider_->y()) : strength->y();
        const int bottom = look_.dock ? (look_.compact ? height() : line_->y()) : divider_->y();
        paintAeroFrame(p, rect(), aeroBlur(*this), top, bottom);
        if (!look_.dock) {
            const QRect sky(9, top + 2, width() - 18, strength->height() - 2);
            paintAeroSky(p, sky);
        }
        return;
    }
    p.fillRect(rect(), s.page);
    paintThemeBackdrop(p, rect(), s.id);
    if (look_.dock) {
        const QRectF head(0, 0, width(), look_.compact ? height() : divider_->y());
        p.fillRect(head, s.id == Theme::Skyline ? QBrush(s.surface) : ramp(head, s.colors.header));
        if (s.instrument()) {
            QColor edge = s.id == Theme::Singularity ? s.colors.brand.back() : s.colors.brand.front();
            edge.setAlpha(s.id == Theme::Reference ? 80 : 154);
            p.fillRect(QRect(0, 0, width(), 1), edge);
            if (!look_.compact && !narrow_) {
                const int top = divider_->geometry().bottom() + 1;
                const int end = status_->isVisible() ? status_->y() : line_->y();
                const int h = qMin(198, end - top);
                const int y = top + (end - top - h) / 2;
                paintInstrumentField(p, QRectF(0, y, width(), h), s, false, 0);
                p.setRenderHint(QPainter::Antialiasing);
                p.setBrush(s.page);
                p.setPen(QPen(s.softLine, .85));
                for (auto group : {source_->geometry().united(raw_->geometry()),
                                   destination_->geometry().united(filtered_->geometry())})
                    p.drawRoundedRect(group.adjusted(-9, -9, 9, 9), s.radius(9), s.radius(9));
            }
        }
    } else if (s.instrument()) {
        // The dial already draws its own artwork inside the suppression area.
        p.fillRect(QRect(0, 0, width(), 1), s.softLine);
    } else if (!s.developer() && s.id != Theme::Skyline) {
        QLinearGradient wash(0, 0, 0, strength->geometry().bottom());
        QColor hot = s.colors.filteredMeter.front();
        hot.setAlpha(16);
        wash.setColorAt(0, Qt::transparent);
        wash.setColorAt(.55, hot);
        wash.setColorAt(1, Qt::transparent);
        p.fillRect(rect(), wash);
    }
    if (s.id == Theme::Skyline) p.fillRect(QRect(0, 0, width(), 2), s.colors.brand[0]);
}
} // namespace vocum
