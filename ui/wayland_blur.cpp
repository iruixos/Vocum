#include "wayland_blur.hpp"

#include "background-effect.h"
#include <QGuiApplication>
#include <QWindow>
#include <qpa/qplatformwindow_p.h>
#include <string_view>

namespace vocum {

WaylandBlur::WaylandBlur(std::function<void()> refresh) : refresh_(std::move(refresh)) {}

WaylandBlur::~WaylandBlur() {
    releaseManager();
    if (registry_) wl_registry_destroy(registry_);
}

void WaylandBlur::disable() {
    disconnect(created_);
    disconnect(destroyed_);
    if (effect_) ext_background_effect_surface_v1_destroy(effect_);
    effect_ = nullptr;
    surface_ = nullptr;
}

void WaylandBlur::releaseManager() {
    disable();
    if (manager_) ext_background_effect_manager_v1_destroy(manager_);
    manager_ = nullptr;
    capable_ = false;
    global_ = 0;
}

bool WaylandBlur::enable(QWindow *window) {
    auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    auto *native = window->nativeInterface<QNativeInterface::Private::QWaylandWindow>();
    if (!app || !app->display() || !app->compositor() || !native) return false;

    if (!registry_) {
        static const ext_background_effect_manager_v1_listener capabilities = {
            [](void *data, ext_background_effect_manager_v1 *, uint32_t flags) {
                auto &self = *static_cast<WaylandBlur *>(data);
                self.capable_ = flags & EXT_BACKGROUND_EFFECT_MANAGER_V1_CAPABILITY_BLUR;
                self.refresh_();
            }};
        static const wl_registry_listener listener = {
            [](void *data, wl_registry *registry, uint32_t id, const char *name, uint32_t version) {
                auto &self = *static_cast<WaylandBlur *>(data);
                const auto &type = ext_background_effect_manager_v1_interface;
                if (self.manager_ || !version || std::string_view(name) != type.name) return;
                self.manager_ =
                    static_cast<ext_background_effect_manager_v1 *>(wl_registry_bind(registry, id, &type, 1));
                if (!self.manager_) return;
                self.global_ = id;
                ext_background_effect_manager_v1_add_listener(self.manager_, &capabilities, data);
            },
            [](void *data, wl_registry *, uint32_t id) {
                auto &self = *static_cast<WaylandBlur *>(data);
                if (!self.manager_ || self.global_ != id) return;
                self.releaseManager();
                self.refresh_();
            }};
        registry_ = wl_display_get_registry(app->display());
        if (registry_) wl_registry_add_listener(registry_, &listener, this);
    }
    if (!capable_) {
        disable();
        return false;
    }

    auto *surface = native->surface();
    if (!created_) {
        using Interface = QNativeInterface::Private::QWaylandWindow;
        created_ = connect(native, &Interface::surfaceCreated, this, refresh_);
        destroyed_ = connect(native, &Interface::surfaceDestroyed, this, [this] {
            if (effect_) ext_background_effect_surface_v1_destroy(effect_);
            effect_ = nullptr;
            surface_ = nullptr;
            refresh_();
        });
    }
    if (!surface) return false;
    if (effect_ && surface_ == surface) return true;
    if (effect_) ext_background_effect_surface_v1_destroy(effect_);
    effect_ = ext_background_effect_manager_v1_get_background_effect(manager_, surface);
    if (!effect_) return false;
    surface_ = surface;
    auto *region = wl_compositor_create_region(app->compositor());
    if (!region) {
        disable();
        return false;
    }
    // The protocol clips the region to the surface. Cover every logical
    // size including client decorations, resizes and fractional scaling.
    wl_region_add(region, 0, 0, 1 << 24, 1 << 24);
    ext_background_effect_surface_v1_set_blur_region(effect_, region);
    wl_region_destroy(region);
    // Qt owns the next wl_surface.commit when the frame is repainted.
    return true;
}

} // namespace vocum
