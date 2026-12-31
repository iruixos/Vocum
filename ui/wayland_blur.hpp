#pragma once

#include <QObject>
#include <functional>

struct ext_background_effect_manager_v1;
struct ext_background_effect_surface_v1;
struct wl_registry;
struct wl_surface;
class QWindow;

namespace vocum {

// Used only with the matching Debian Qt in the portable bundles, and only
// when the KDE implementation does not provide blur. Observe Qt's display
// asynchronously. No extra display connection, event loop or round trips.
class WaylandBlur final : public QObject {
  public:
    explicit WaylandBlur(std::function<void()> refresh);
    ~WaylandBlur() override;
    bool enable(QWindow *window);
    void disable();

  private:
    void releaseManager();

    std::function<void()> refresh_;
    wl_registry *registry_ = nullptr;
    ext_background_effect_manager_v1 *manager_ = nullptr;
    ext_background_effect_surface_v1 *effect_ = nullptr;
    wl_surface *surface_ = nullptr;
    uint32_t global_ = 0;
    bool capable_ = false;
    QMetaObject::Connection created_, destroyed_;
};

} // namespace vocum
