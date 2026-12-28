#include "BlurEffect.h"

#include <QGuiApplication>
#include <QWidget>
#include <QWindow>

#ifdef ELVE_WAYLAND_BLUR
#include <qpa/qplatformnativeinterface.h>
#include <wayland-client.h>
#include "ext-background-effect-v1-client-protocol.h"
#include "server-decoration-palette-client-protocol.h"
#include <cstring>

namespace {

struct Globals {
    wl_compositor *compositor = nullptr;
    ext_background_effect_manager_v1 *manager = nullptr;
    uint32_t capabilities = 0;
    org_kde_kwin_server_decoration_palette_manager *palettes = nullptr;
    bool offered = false;
    bool bind = true;
};

void onCapabilities(void *data, ext_background_effect_manager_v1 *, uint32_t flags)
{
    static_cast<Globals *>(data)->capabilities = flags;
}
const ext_background_effect_manager_v1_listener managerListener = {onCapabilities};

void onGlobal(void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t)
{
    auto *g = static_cast<Globals *>(data);
    if (!std::strcmp(interface, ext_background_effect_manager_v1_interface.name)) {
        g->offered = true;
        if (!g->bind)
            return;
        g->manager = static_cast<ext_background_effect_manager_v1 *>(
            wl_registry_bind(registry, name, &ext_background_effect_manager_v1_interface, 1));
        ext_background_effect_manager_v1_add_listener(g->manager, &managerListener, g);
    } else if (g->bind
               && !std::strcmp(interface,
                               org_kde_kwin_server_decoration_palette_manager_interface.name)) {
        g->palettes = static_cast<org_kde_kwin_server_decoration_palette_manager *>(wl_registry_bind(
            registry, name, &org_kde_kwin_server_decoration_palette_manager_interface, 1));
    } else if (g->bind && !std::strcmp(interface, wl_compositor_interface.name)) {
        g->compositor = static_cast<wl_compositor *>(
            wl_registry_bind(registry, name, &wl_compositor_interface, 1));
    }
}
void onGlobalRemove(void *, wl_registry *, uint32_t) {}
const wl_registry_listener registryListener = {onGlobal, onGlobalRemove};

} // namespace

struct BlurEffect::Private {
    wl_display *display = nullptr;
    wl_event_queue *queue = nullptr; // separate from Qt's own events
    wl_registry *registry = nullptr;
    Globals globals;
    ext_background_effect_surface_v1 *effect = nullptr;
    wl_surface *surface = nullptr;
    QRect sent; // last region given to the compositor
    org_kde_kwin_server_decoration_palette *palette = nullptr;
    wl_surface *paletteSurface = nullptr;
    QString paletteSent;
};

bool BlurEffect::compositorHasProtocol()
{
    wl_display *display = wl_display_connect(nullptr);
    if (!display)
        return false;
    Globals globals;
    globals.bind = false;
    wl_registry *registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &registryListener, &globals);
    wl_display_roundtrip(display);
    wl_registry_destroy(registry);
    wl_display_disconnect(display);
    return globals.offered;
}

BlurEffect::BlurEffect(QWidget *window)
    : QObject(window), m_window(window), d(new Private)
{
    if (!QGuiApplication::platformName().startsWith("wayland"))
        return;
    d->display = static_cast<wl_display *>(
        QGuiApplication::platformNativeInterface()->nativeResourceForIntegration("wl_display"));
    if (!d->display)
        return;
    d->queue = wl_display_create_queue(d->display);
    auto *wrapper = static_cast<wl_display *>(wl_proxy_create_wrapper(d->display));
    wl_proxy_set_queue(reinterpret_cast<wl_proxy *>(wrapper), d->queue);
    d->registry = wl_display_get_registry(wrapper);
    wl_proxy_wrapper_destroy(wrapper);
    wl_registry_add_listener(d->registry, &registryListener, &d->globals);
    wl_display_roundtrip_queue(d->display, d->queue); // globals
    wl_display_roundtrip_queue(d->display, d->queue); // capabilities
}

BlurEffect::~BlurEffect()
{
    // At application exit Qt may already have closed the connection.
    if (d->display && !QCoreApplication::closingDown()) {
        if (d->effect)
            ext_background_effect_surface_v1_destroy(d->effect);
        if (d->palette)
            org_kde_kwin_server_decoration_palette_release(d->palette);
        if (d->globals.palettes)
            org_kde_kwin_server_decoration_palette_manager_destroy(d->globals.palettes);
        if (d->globals.manager)
            ext_background_effect_manager_v1_destroy(d->globals.manager);
        if (d->globals.compositor)
            wl_compositor_destroy(d->globals.compositor);
        wl_registry_destroy(d->registry);
        wl_event_queue_destroy(d->queue);
    }
    delete d;
}

QString BlurEffect::unavailableReason()
{
    if (!d->display)
        return QStringLiteral("Blur needs a Wayland session.");
    wl_display_dispatch_queue_pending(d->display, d->queue);
    if (!d->globals.manager || !d->globals.compositor)
        return QStringLiteral("This compositor does not offer ext-background-effect-v1.");
    if (!(d->globals.capabilities & EXT_BACKGROUND_EFFECT_MANAGER_V1_CAPABILITY_BLUR))
        return QStringLiteral("Blur is switched off in the compositor.");
    return {};
}

void BlurEffect::setArea(const QRect &area)
{
    if (!d->display || !d->globals.manager || !d->globals.compositor)
        return;
    QWindow *window = m_window->windowHandle();
    if (!window)
        return;
    auto *surface = static_cast<wl_surface *>(
        QGuiApplication::platformNativeInterface()->nativeResourceForWindow("surface", window));

    if (surface != d->surface) { // first use, or Qt made a new surface
        if (d->effect)
            ext_background_effect_surface_v1_destroy(d->effect);
        d->effect = nullptr;
        d->surface = surface;
        d->sent = QRect();
    }
    if (!surface || (!d->effect && area.isEmpty()))
        return;
    if (!d->effect)
        d->effect = ext_background_effect_manager_v1_get_background_effect(d->globals.manager,
                                                                           surface);
    // Client-side decorations are part of the surface and push the content down.
    const QMargins frame = window->frameMargins();
    const QRect wanted = area.isEmpty() ? QRect() : area.translated(frame.left(), frame.top());
    if (wanted == d->sent)
        return;
    d->sent = wanted;

    if (wanted.isEmpty()) {
        ext_background_effect_surface_v1_set_blur_region(d->effect, nullptr);
    } else {
        wl_region *region = wl_compositor_create_region(d->globals.compositor);
        wl_region_add(region, wanted.x(), wanted.y(), wanted.width(), wanted.height());
        ext_background_effect_surface_v1_set_blur_region(d->effect, region);
        wl_region_destroy(region);
    }
    m_window->update(); // the region takes effect with the next surface commit
}

void BlurEffect::setTitleBarPalette(const QString &path)
{
    if (!d->display || !d->globals.palettes || !m_window->windowHandle())
        return;
    auto *surface = static_cast<wl_surface *>(
        QGuiApplication::platformNativeInterface()->nativeResourceForWindow("surface",
                                                                           m_window->windowHandle()));
    if (surface != d->paletteSurface) {
        if (d->palette)
            org_kde_kwin_server_decoration_palette_release(d->palette);
        d->palette = nullptr;
        d->paletteSurface = surface;
        d->paletteSent.clear();
    }
    if (!surface || path == d->paletteSent)
        return;
    if (!d->palette)
        d->palette = org_kde_kwin_server_decoration_palette_manager_create(d->globals.palettes,
                                                                          surface);
    org_kde_kwin_server_decoration_palette_set_palette(d->palette, path.toUtf8().constData());
    d->paletteSent = path;
}

#else // built without Wayland support

struct BlurEffect::Private {};
bool BlurEffect::compositorHasProtocol() { return false; }
BlurEffect::BlurEffect(QWidget *window) : QObject(window), m_window(window), d(nullptr) {}
BlurEffect::~BlurEffect() = default;
QString BlurEffect::unavailableReason() { return QStringLiteral("This build has no Wayland support."); }
void BlurEffect::setArea(const QRect &) {}
void BlurEffect::setTitleBarPalette(const QString &) {}

#endif
