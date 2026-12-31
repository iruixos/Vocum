#include "aero.hpp"
#include "theme.hpp"
#ifdef VOCUM_BUNDLED_BLUR
#include "wayland_blur.hpp"
#endif

#include <KWindowEffects>
#include <KWindowSystem>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QTimer>
#include <QWindow>

namespace vocum {
namespace {

constexpr char blurProperty[] = "vocumBlurBehind";

class GlassSurface final : public QObject {
  public:
    explicit GlassSurface(QWidget &host) : QObject(&host), host_(host) {
        host_.setAttribute(Qt::WA_TranslucentBackground);
        host_.installEventFilter(this);
        // The Wayland registry and native surface can arrive after Show.
        // Check again when the desktop gains or loses its blur effect.
        refresh_.setInterval(2500);
        connect(&refresh_, &QTimer::timeout, this, [this] { sync(); });
    }

  private:
    bool eventFilter(QObject *, QEvent *event) override {
        switch (event->type()) {
        case QEvent::Show:
        case QEvent::WinIdChange:
        case QEvent::WindowActivate:
        case QEvent::StyleChange:
        case QEvent::WindowStateChange:
            schedule();
            break;
        case QEvent::Hide:
            refresh_.stop();
            // A hidden Wayland surface can be destroyed and recreated.
            if (active_) KWindowEffects::enableBlurBehind(active_, false);
            active_.clear();
#ifdef VOCUM_BUNDLED_BLUR
            extension_.disable();
#endif
            // Start the next surface opaque, then repaint when blur is ready.
            if (host_.property(blurProperty).toBool()) host_.setProperty(blurProperty, false);
            break;
        default:
            break;
        }
        return false;
    }

    void schedule() {
        if (pending_) return;
        pending_ = true;
        QTimer::singleShot(0, this, [this] {
            pending_ = false;
            sync();
        });
    }

    void sync() {
        auto *handle = host_.windowHandle();
        const bool wanted = handle && host_.isVisible() && !host_.isMinimized() &&
                            currentStyle().id == Theme::Aero && handle->format().alphaBufferSize() != 0 &&
                            (KWindowSystem::isPlatformWayland() || KWindowSystem::isPlatformX11());
        if (wanted && !refresh_.isActive()) refresh_.start();
        if (!wanted) refresh_.stop();
        bool available = wanted && KWindowEffects::isEffectAvailable(KWindowEffects::BlurBehind);
#ifdef VOCUM_BUNDLED_BLUR
        // Never request two background-effect objects for the same surface.
        if (!wanted || available) extension_.disable();
#endif
        if (available && active_ != handle) {
            KWindowEffects::enableBlurBehind(handle);
            active_ = handle;
        } else if (!available && active_) {
            KWindowEffects::enableBlurBehind(active_, false);
            active_.clear();
        }
#ifdef VOCUM_BUNDLED_BLUR
        if (wanted && !available && KWindowSystem::isPlatformWayland()) available = extension_.enable(handle);
#endif
        if (host_.property(blurProperty).toBool() != available) {
            host_.setProperty(blurProperty, available);
            host_.update();
        }
    }

    QWidget &host_;
    QPointer<QWindow> active_;
    QTimer refresh_;
    bool pending_ = false;
#ifdef VOCUM_BUNDLED_BLUR
    WaylandBlur extension_{[this] { schedule(); }};
#endif
};

void edge(QPainter &p, const QRectF &bounds, const QColor &outer, const QColor &inner) {
    p.setBrush(Qt::NoBrush);
    p.setPen(outer);
    p.drawRect(bounds.adjusted(.5, .5, -.5, -.5));
    p.setPen(inner);
    p.drawRect(bounds.adjusted(1.5, 1.5, -1.5, -1.5));
}

// A lightly frosted backing keeps dark captions readable over both a
// white editor and a black desktop. The exposed rim has less pigment.
void glass(QPainter &p, const QRectF &r, bool blur) {
    p.save();
    p.setCompositionMode(QPainter::CompositionMode_Source);
    if (blur) {
        p.fillRect(r, QColor(72, 173, 199, 84));
    } else {
        QLinearGradient sky(r.topLeft(), r.bottomRight());
        sky.setColorAt(0, QColor("#60a4d2"));
        sky.setColorAt(.38, QColor("#41b6c3"));
        sky.setColorAt(.76, QColor("#71cabe"));
        sky.setColorAt(1, QColor("#9acff3"));
        p.fillRect(r, sky);
    }
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    QLinearGradient tint(r.topLeft(), r.topRight());
    tint.setColorAt(0, QColor(190, 237, 255, 144));
    tint.setColorAt(.39, QColor(203, 244, 248, 92));
    tint.setColorAt(.69, QColor(112, 217, 214, 88));
    tint.setColorAt(1, QColor(154, 219, 255, 126));
    p.fillRect(r, tint);
    QLinearGradient streak(r.topLeft(), r.topRight() + QPointF(0, r.width() * .36));
    for (auto start : {.09, .16, .58, .84}) {
        streak.setColorAt(start, Qt::transparent);
        streak.setColorAt(start + .002, QColor(255, 255, 255, 82));
        streak.setColorAt(start + .06, Qt::transparent);
    }
    p.fillRect(r, streak);
    p.restore();
}

void caption(QPainter &p, const QRectF &r) {
    if (r.isEmpty()) return;
    QLinearGradient shine(r.topLeft(), r.bottomLeft());
    shine.setColorAt(0, QColor(255, 255, 255, 189));
    shine.setColorAt(.47, QColor(247, 254, 255, 111));
    shine.setColorAt(.49, QColor(196, 229, 247, 76));
    shine.setColorAt(1, QColor(224, 250, 255, 125));
    p.fillRect(r, shine);
}

} // namespace

void prepareAero(QWidget &window) { new GlassSurface(window); }

bool aeroBlur(const QWidget &widget) { return widget.window()->property(blurProperty).toBool(); }

AeroDialog::AeroDialog(QWidget *parent) : QDialog(parent) { prepareAero(*this); }

void AeroDialog::paintEvent(QPaintEvent *event) {
    QDialog::paintEvent(event);
    QPainter p(this);
    if (currentStyle().id != Theme::Aero) {
        p.fillRect(rect(), currentStyle().page);
        return;
    }

    if (!glassSidebar_) {
        paintAeroFrame(p, rect(), aeroBlur(*this), 8, height() - 8);
        return;
    }
    const auto side = glassSidebar_->geometry();
    glass(p, rect(), aeroBlur(*this));
    QLinearGradient rail(side.topLeft(), side.bottomLeft());
    rail.setColorAt(0, QColor(25, 86, 145, 222));
    rail.setColorAt(.46, QColor(0, 85, 121, 214));
    rail.setColorAt(1, QColor(9, 119, 79, 235));
    p.fillRect(side, rail);
    p.save();
    p.setClipRect(side);
    p.setRenderHint(QPainter::Antialiasing);
    for (int i = 0; i < 9; ++i) {
        QPainterPath band;
        band.moveTo(side.left(), side.bottom() - 42 - 7 * i);
        band.cubicTo(side.right() * .65, side.bottom() - 50 - 9 * i, side.right() * .82, side.bottom() - 160,
                     side.right() + 12, side.bottom() - 180 - 2 * i);
        p.setPen(QPen(QColor(179, 250, 239, i ? 37 : 86), i ? 1. : 2.));
        p.drawPath(band);
    }
    p.restore();
    edge(p, side, QColor("#315979"), QColor(229, 254, 255, 125));
    caption(p, QRectF(0, side.bottom() + 1, width(), height() - side.height()));
    edge(p, rect(), QColor("#467085"), QColor(255, 255, 255, 172));
}

void paintAeroFrame(QPainter &p, const QRect &bounds, bool blur, int header, int footer) {
    p.save();
    const QRectF outer(bounds);
    glass(p, outer, blur);
    caption(p, QRectF(0, 0, outer.width(), header));
    caption(p, QRectF(0, footer, outer.width(), outer.height() - footer));
    const QRectF content(7, header, outer.width() - 14, footer - header);
    if (!content.isEmpty()) {
        QLinearGradient sheet(content.topLeft(), content.bottomLeft());
        sheet.setColorAt(0, QColor("#f5fcff"));
        sheet.setColorAt(.51, QColor("#ffffff"));
        sheet.setColorAt(1, QColor("#e6f4ff"));
        p.fillRect(content, sheet);
        edge(p, content.adjusted(-1, -1, 1, 1), QColor(255, 255, 255, 206), QColor("#4c7c97"));
    }
    edge(p, outer, QColor("#39677e"), QColor(255, 255, 255, 193));
    p.restore();
}

// Flowing light bands in local coordinates, shared by Orbit and the gallery.
void paintAeroSky(QPainter &p, const QRectF &r) {
    if (r.isEmpty()) return;
    p.save();
    p.setClipRect(r, Qt::IntersectClip);
    p.translate(r.topLeft());
    p.scale(r.width() / 420., r.height() / 280.);
    p.setRenderHint(QPainter::Antialiasing);
    const QRect sky(0, 0, 420, 280);
    QLinearGradient dusk(66, 0, 247, 284);
    dusk.setColorAt(0, QColor("#083b60"));
    dusk.setColorAt(.36, QColor("#026676"));
    dusk.setColorAt(.78, QColor("#128faa"));
    dusk.setColorAt(1, QColor("#80e9ff"));
    p.fillRect(sky, dusk);
    QRadialGradient grass(54, 335, 264);
    grass.setColorAt(.12, QColor("#e1fb4d"));
    grass.setColorAt(.36, QColor("#72d543"));
    grass.setColorAt(.65, QColor(12, 180, 94, 165));
    grass.setColorAt(1, Qt::transparent);
    p.fillRect(sky, grass);
    QLinearGradient shafts(0, 0, 398, -94);
    for (const auto x : {.19, .52, .71, .91}) {
        shafts.setColorAt(x - .05, Qt::transparent);
        shafts.setColorAt(x, QColor(169, 255, 245, 48));
        shafts.setColorAt(x + .014, Qt::transparent);
    }
    p.fillRect(sky, shafts);
    for (int i = 0; i < 10; ++i) {
        QPainterPath stream;
        stream.moveTo(-4, 172 + i * 7.);
        stream.cubicTo(102, 284 + i * 1.5, 337, 299 - i * 4., 426, 95 + i * 8.);
        p.setPen(QPen(QColor(223, 255, 255, i == 3 ? 190 : 48), i == 3 ? 1.6 : .8));
        p.drawPath(stream);
        if (i == 3) {
            p.setPen(QPen(QColor(191, 255, 251, 34), 10));
            p.drawPath(stream);
        }
    }
    p.restore();
}

void paintAeroLens(QPainter &p, bool focus) {
    p.save();
    auto disc = [&](double radius, const QBrush &fill, const QColor &rim) {
        p.setPen(QPen(rim, 1.));
        p.setBrush(fill);
        p.drawEllipse(QPointF(), radius, radius);
    };
    QRadialGradient halo(0, 6, 134);
    halo.setColorAt(.80, QColor(3, 27, 44, 201));
    halo.setColorAt(1, Qt::transparent);
    disc(138, halo, Qt::transparent);
    disc(108, QColor(3, 35, 63, 176), QColor(216, 251, 255, 93));
    QLinearGradient chrome(0, -93, 0, 93);
    chrome.setColorAt(0, Qt::white);
    chrome.setColorAt(.41, QColor("#b6dced"));
    chrome.setColorAt(.56, QColor("#4e8ea2"));
    chrome.setColorAt(1, QColor("#c8faff"));
    disc(94, chrome, focus ? QColor("#fff078") : QColor("#0a4258"));
    QRadialGradient orb(0, 102, 192);
    orb.setColorAt(.03, QColor("#57f7ff"));
    orb.setColorAt(.23, QColor("#006b93"));
    orb.setColorAt(.46, QColor("#035b95"));
    orb.setColorAt(.73, QColor("#003768"));
    orb.setColorAt(1, QColor("#1283b7"));
    disc(91, orb, QColor("#003352"));
    QLinearGradient gloss(0, -88, 0, -5);
    gloss.setColorAt(0, QColor(255, 255, 255, 215));
    gloss.setColorAt(.51, QColor(194, 246, 255, 87));
    gloss.setColorAt(1, QColor(182, 244, 255, 15));
    QPainterPath glint;
    glint.moveTo(-83, -19);
    glint.cubicTo(-68, -111, 68, -111, 83, -19);
    glint.cubicTo(41, 4, -41, 4, -83, -19);
    p.setPen(Qt::NoPen);
    p.fillPath(glint, gloss);
    if (focus) {
        p.setPen(QPen(QColor("#ffe366"), 2.));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QPointF(), 94, 94);
    }
    p.restore();
}

void paintAeroButton(QPainter &p, const QRectF &r, bool hovered, bool focused, bool selected) {
    p.save();
    const bool lit = hovered || focused || selected;
    QLinearGradient bevel(r.topLeft(), r.bottomLeft());
    bevel.setColorAt(0, QColor(selected ? "#76c2e3" : "#ffffff"));
    bevel.setColorAt(.48, QColor(lit ? "#d7f6ff" : "#f6fbfe"));
    bevel.setColorAt(.5, QColor(lit ? "#a1d8f0" : "#d8e8f4"));
    bevel.setColorAt(1, QColor(lit ? "#c1eeff" : "#ecf6fc"));
    p.setBrush(bevel);
    p.setPen(QPen(QColor(lit ? "#006593" : "#6b8aa1"), focused ? 2. : 1.));
    p.drawRoundedRect(r, 4, 4);
    p.setBrush(Qt::NoBrush);
    p.setPen(QColor(255, 255, 255, 184));
    p.drawRoundedRect(r.adjusted(1.5, 1.5, -1.5, -1.5), 3, 3);
    p.restore();
}

} // namespace vocum
