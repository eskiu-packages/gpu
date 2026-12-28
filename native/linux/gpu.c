// <gpu/ui> on Linux (the GTK 4 host): NativeView("gpu") is a widget that holds a surface of
// its own over its area, which wgpu draws into with no copy: a Wayland subsurface of the
// window's surface, or an X11 child window of the window's. Neither takes input (the
// subsurface's input region is empty; the child window selects no events, so they go to the
// window), so the mouse and keys reach GTK as usual. On the "gpu" channel it sends "resize W
// H" and "destroy" as the other hosts do, the mouse as touches ("touch TIME_MS 1 ID PHASE X
// Y", <gpu/touch>: the left button is id 0, the right one id 1) and the keyboard as "key down
// NAME" and "key up NAME" (use_gpu_keys).
//
// The surface sits above the window's own drawing, so ui views laid over a GpuView are hidden
// under it on Linux.
// GTK 4.18 deprecates its X11 calls (the backend stays): X11 is still a backend to serve.
#define GDK_DISABLE_DEPRECATION_WARNINGS
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "ui_native.h"
#ifdef GDK_WINDOWING_WAYLAND
#include <gdk/wayland/gdkwayland.h>
#include <wayland-client.h>
#endif
#ifdef GDK_WINDOWING_X11
#include <gdk/x11/gdkx.h>
#include <X11/Xlib.h>
#endif

enum { GPU_NONE, GPU_WAYLAND, GPU_X11 };

typedef struct {
    GtkWidget *area;
    int kind;
    void *display;
#ifdef GDK_WINDOWING_WAYLAND
    struct wl_surface *surface;
    struct wl_subsurface *subsurface;
#endif
#ifdef GDK_WINDOWING_X11
    Window window;
#endif
    int x, y;             // the view's origin in the window's surface, in points
    int width, height;    // the drawable, in pixels
    int scale;
    guint tick;
    int pressed[2];
} GpuView;

static GpuView *live;

#ifdef GDK_WINDOWING_WAYLAND
static struct wl_subcompositor *subcompositor;

static void registry_global(void *data, struct wl_registry *registry, uint32_t name, const char *interface, uint32_t version) {
    (void)data;
    (void)version;
    if (strcmp(interface, wl_subcompositor_interface.name) == 0)
        subcompositor = wl_registry_bind(registry, name, &wl_subcompositor_interface, 1);
}

static void registry_remove(void *data, struct wl_registry *registry, uint32_t name) {
    (void)data;
    (void)registry;
    (void)name;
}

static const struct wl_registry_listener registry_listener = {registry_global, registry_remove};

// GDK does not hand out the subcompositor: bind it once, on a queue of our own so GDK's
// dispatch is not disturbed.
static struct wl_subcompositor *get_subcompositor(struct wl_display *display) {
    if (subcompositor) return subcompositor;
    struct wl_event_queue *queue = wl_display_create_queue(display);
    struct wl_display *wrapped = wl_proxy_create_wrapper(display);
    wl_proxy_set_queue((struct wl_proxy *)wrapped, queue);
    struct wl_registry *registry = wl_display_get_registry(wrapped);
    wl_registry_add_listener(registry, &registry_listener, NULL);
    wl_display_roundtrip_queue(display, queue);
    // Proxies made from the subcompositor (the subsurfaces) take its queue: give it the
    // default one before this queue goes.
    if (subcompositor) wl_proxy_set_queue((struct wl_proxy *)subcompositor, NULL);
    wl_registry_destroy(registry);
    wl_proxy_wrapper_destroy(wrapped);
    wl_event_queue_destroy(queue);
    return subcompositor;
}
#endif

// The window's surface and the view's origin in it, in points.
static GdkSurface *origin(GpuView *v, int *x, int *y) {
    GtkNative *native = gtk_widget_get_native(v->area);
    if (!native) return NULL;
    graphene_point_t at = GRAPHENE_POINT_INIT(0, 0);
    if (!gtk_widget_compute_point(v->area, GTK_WIDGET(native), &at, &at)) return NULL;
    double sx = 0, sy = 0;
    gtk_native_get_surface_transform(native, &sx, &sy);
    *x = (int)(at.x + sx + 0.5);
    *y = (int)(at.y + sy + 0.5);
    return gtk_native_get_surface(native);
}

static void create_surface(GpuView *v, GdkSurface *parent) {
    GdkDisplay *display = gdk_surface_get_display(parent);
#ifdef GDK_WINDOWING_WAYLAND
    if (GDK_IS_WAYLAND_DISPLAY(display)) {
        struct wl_display *wl = gdk_wayland_display_get_wl_display(display);
        struct wl_compositor *compositor = gdk_wayland_display_get_wl_compositor(display);
        struct wl_subcompositor *sub = get_subcompositor(wl);
        if (!compositor || !sub) return;
        v->surface = wl_compositor_create_surface(compositor);
        v->subsurface = wl_subcompositor_get_subsurface(sub, v->surface, gdk_wayland_surface_get_wl_surface(parent));
        wl_subsurface_set_desync(v->subsurface);
        struct wl_region *none = wl_compositor_create_region(compositor);
        wl_surface_set_input_region(v->surface, none);
        wl_region_destroy(none);
        wl_surface_commit(v->surface);
        v->kind = GPU_WAYLAND;
        v->display = wl;
        return;
    }
#endif
#ifdef GDK_WINDOWING_X11
    if (GDK_IS_X11_DISPLAY(display)) {
        Display *x = gdk_x11_display_get_xdisplay(display);
        XSetWindowAttributes attributes = {0};
        attributes.background_pixmap = None;
        v->window = XCreateWindow(x, gdk_x11_surface_get_xid(parent), 0, 0, 1, 1, 0, CopyFromParent, InputOutput,
                                  CopyFromParent, CWBackPixmap, &attributes);
        XMapWindow(x, v->window);
        XFlush(x);
        v->kind = GPU_X11;
        v->display = x;
    }
#endif
}

static void destroy_surface(GpuView *v) {
#ifdef GDK_WINDOWING_WAYLAND
    if (v->kind == GPU_WAYLAND) {
        wl_subsurface_destroy(v->subsurface);
        wl_surface_destroy(v->surface);
        v->subsurface = NULL;
        v->surface = NULL;
    }
#endif
#ifdef GDK_WINDOWING_X11
    if (v->kind == GPU_X11) {
        XDestroyWindow((Display *)v->display, v->window);
        XFlush((Display *)v->display);
        v->window = 0;
    }
#endif
    v->kind = GPU_NONE;
    v->display = NULL;
}

// Each frame: keeps the surface over the view (it moves with the layout) and sends "resize"
// when the drawable's size changes.
static gboolean tick(GtkWidget *widget, GdkFrameClock *clock, gpointer data) {
    (void)widget;
    (void)clock;
    GpuView *v = data;
    int x = 0, y = 0;
    GdkSurface *parent = origin(v, &x, &y);
    if (!parent) return G_SOURCE_CONTINUE;
    if (v->kind == GPU_NONE) create_surface(v, parent);
    if (v->kind == GPU_NONE) return G_SOURCE_CONTINUE;
    int scale = gdk_surface_get_scale_factor(parent);
    if (scale < 1) scale = 1;
    int w = gtk_widget_get_width(v->area) * scale;
    int h = gtk_widget_get_height(v->area) * scale;
    if (w <= 0 || h <= 0) return G_SOURCE_CONTINUE;
    int moved = x != v->x || y != v->y;
    int resized = w != v->width || h != v->height || scale != v->scale;
    if (!moved && !resized) return G_SOURCE_CONTINUE;
    v->x = x;
    v->y = y;
#ifdef GDK_WINDOWING_WAYLAND
    if (v->kind == GPU_WAYLAND) {
        wl_subsurface_set_position(v->subsurface, x, y);
        if (scale != v->scale) wl_surface_set_buffer_scale(v->surface, scale);
        wl_surface_commit(v->surface);
    }
#endif
#ifdef GDK_WINDOWING_X11
    if (v->kind == GPU_X11) {
        XMoveResizeWindow((Display *)v->display, v->window, x * scale, y * scale, (unsigned)w, (unsigned)h);
        XFlush((Display *)v->display);
    }
#endif
    v->scale = scale;
    if (resized) {
        v->width = w;
        v->height = h;
        live = v;
        char payload[48];
        snprintf(payload, sizeof payload, "resize %d %d", w, h);
        ui_native_emit("gpu", payload);
    }
    return G_SOURCE_CONTINUE;
}

static void send_touch(GpuView *v, GdkEvent *event, int ident, int phase) {
    double ex = 0, ey = 0;
    gdk_event_get_position(event, &ex, &ey);
    int scale = v->scale > 0 ? v->scale : 1;
    char payload[96];
    snprintf(payload, sizeof payload, "touch %u 1 %d %d %d %d", gdk_event_get_time(event), ident, phase,
             (int)((ex - v->x) * scale + 0.5), (int)((ey - v->y) * scale + 0.5));
    ui_native_emit("gpu", payload);
}

// The mouse over the view: positions come in the window surface's points.
static gboolean on_event(GtkEventControllerLegacy *controller, GdkEvent *event, gpointer data) {
    (void)controller;
    GpuView *v = data;
    GdkEventType type = gdk_event_get_event_type(event);
    if (type == GDK_BUTTON_PRESS || type == GDK_BUTTON_RELEASE) {
        guint button = gdk_button_event_get_button(event);
        int ident = button == 1 ? 0 : (button == 3 ? 1 : -1);
        if (ident < 0) return FALSE;
        if (type == GDK_BUTTON_PRESS) gtk_widget_grab_focus(v->area);
        v->pressed[ident] = type == GDK_BUTTON_PRESS;
        send_touch(v, event, ident, type == GDK_BUTTON_PRESS ? 0 : 2);
        return TRUE;
    }
    if (type == GDK_MOTION_NOTIFY) {
        for (int i = 0; i < 2; i++)
            if (v->pressed[i]) send_touch(v, event, i, 1);
        return v->pressed[0] || v->pressed[1];
    }
    return FALSE;
}

static void unrealized(GtkWidget *widget, gpointer data) {
    (void)widget;
    GpuView *v = data;
    if (live == v) {
        live = NULL;
        ui_native_emit("gpu", "destroy");
    }
    destroy_surface(v);
    v->width = v->height = v->scale = 0;
    v->x = v->y = -1;
}

static void freed(gpointer data) {
    GpuView *v = data;
    if (live == v) live = NULL;
    destroy_surface(v);
    g_free(v);
}

// A key's name: a letter or digit in lower case, or a word for the others; NULL for the rest.
static const char *key_name(guint keyval, char *letter) {
    switch (keyval) {
    case GDK_KEY_space: return "space";
    case GDK_KEY_Tab: return "tab";
    case GDK_KEY_Escape: return "escape";
    case GDK_KEY_Return: case GDK_KEY_KP_Enter: return "return";
    case GDK_KEY_BackSpace: return "backspace";
    case GDK_KEY_Left: return "left";
    case GDK_KEY_Right: return "right";
    case GDK_KEY_Down: return "down";
    case GDK_KEY_Up: return "up";
    case GDK_KEY_Shift_L: case GDK_KEY_Shift_R: return "shift";
    default: break;
    }
    guint32 c = gdk_keyval_to_unicode(gdk_keyval_to_lower(keyval));
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
        letter[0] = (char)c;
        letter[1] = 0;
        return letter;
    }
    return NULL;
}

// While a GpuView is in the window its keys are the app's, but those of a text field being
// typed in and those with Control, Alt or Super (shortcuts). Escape goes on to the host too.
static gboolean on_key(GtkEventControllerKey *controller, guint keyval, guint keycode, GdkModifierType state, gpointer down) {
    (void)keycode;
    GtkWidget *window = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(controller));
    if (!live || gtk_widget_get_root(live->area) != GTK_ROOT(window)) return FALSE;
    GtkWidget *focus = gtk_root_get_focus(GTK_ROOT(window));
    if (focus && (GTK_IS_EDITABLE(focus) || GTK_IS_TEXT_VIEW(focus))) return FALSE;
    char letter[2];
    const char *name = key_name(keyval, letter);
    if (!name) return FALSE;
    int is_shift = strcmp(name, "shift") == 0;
    if (!is_shift && (state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK))) return FALSE;
    char payload[48];
    snprintf(payload, sizeof payload, "key %s %s", down ? "down" : "up", name);
    ui_native_emit("gpu", payload);
    return !is_shift && strcmp(name, "escape") != 0;
}

// Keys held down, by keycode: GTK reports a key's repeats as presses, which are dropped here
// as the other hosts drop them.
static guint held[16];

static int held_index(guint keycode) {
    for (int i = 0; i < 16; i++)
        if (held[i] == keycode) return i;
    return -1;
}

static gboolean key_pressed(GtkEventControllerKey *controller, guint keyval, guint keycode, GdkModifierType state, gpointer data) {
    (void)data;
    if (held_index(keycode) >= 0) {
        char letter[2];
        const char *name = key_name(keyval, letter);
        return live && name && strcmp(name, "escape") != 0 && strcmp(name, "shift") != 0 &&
               !(state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK));
    }
    int slot = held_index(0);
    if (slot >= 0) held[slot] = keycode;
    return on_key(controller, keyval, keycode, state, (gpointer)1);
}

static void key_released(GtkEventControllerKey *controller, guint keyval, guint keycode, GdkModifierType state, gpointer data) {
    (void)data;
    int slot = held_index(keycode);
    if (slot >= 0) held[slot] = 0;
    on_key(controller, keyval, keycode, state, NULL);
}

// Another window has the keyboard: the keys held are released.
static void active_changed(GObject *window, GParamSpec *spec, gpointer data) {
    (void)spec;
    (void)data;
    if (gtk_window_is_active(GTK_WINDOW(window))) return;
    memset(held, 0, sizeof held);
    if (live) ui_native_emit("gpu", "blur");
}

// The window's key controller, added once per window, in the capture phase (ahead of the
// focused widget).
static void watch_window(GtkWidget *area) {
    GtkRoot *root = gtk_widget_get_root(area);
    if (!root || g_object_get_data(G_OBJECT(root), "eskiu-gpu-keys")) return;
    GtkEventController *keys = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
    g_signal_connect(keys, "key-pressed", G_CALLBACK(key_pressed), NULL);
    g_signal_connect(keys, "key-released", G_CALLBACK(key_released), NULL);
    gtk_widget_add_controller(GTK_WIDGET(root), keys);
    g_object_set_data(G_OBJECT(root), "eskiu-gpu-keys", keys);
    if (GTK_IS_WINDOW(root)) g_signal_connect(root, "notify::is-active", G_CALLBACK(active_changed), NULL);
}

static void realized(GtkWidget *area, gpointer data) {
    (void)data;
    watch_window(area);
}

static GtkWidget *create(UiViewEmitter *emitter) {
    (void)emitter;
    GpuView *v = g_new0(GpuView, 1);
    v->area = gtk_drawing_area_new();
    v->x = v->y = -1;
    gtk_widget_set_focusable(v->area, TRUE);
    gtk_widget_set_hexpand(v->area, TRUE);
    gtk_widget_set_vexpand(v->area, TRUE);
    GtkEventController *mouse = gtk_event_controller_legacy_new();
    g_signal_connect(mouse, "event", G_CALLBACK(on_event), v);
    gtk_widget_add_controller(v->area, mouse);
    g_signal_connect(v->area, "realize", G_CALLBACK(realized), v);
    g_signal_connect(v->area, "unrealize", G_CALLBACK(unrealized), v);
    v->tick = gtk_widget_add_tick_callback(v->area, tick, v, NULL);
    g_object_set_data_full(G_OBJECT(v->area), "eskiu-gpu-view", v, freed);
    return v->area;
}

static void set(GtkWidget *view, const char *name, const char *value) {
    (void)view;
    (void)name;
    (void)value;
}

// The live view's surface (a wl_surface*, or an X11 Window as a pointer) and its size in
// pixels; NULL until it is laid out.
void *gpu_ui_native_handle(int *width, int *height) {
    if (!live || live->kind == GPU_NONE || live->width <= 0 || live->height <= 0) {
        if (width) *width = 0;
        if (height) *height = 0;
        return NULL;
    }
    if (width) *width = live->width;
    if (height) *height = live->height;
#ifdef GDK_WINDOWING_WAYLAND
    if (live->kind == GPU_WAYLAND) return live->surface;
#endif
#ifdef GDK_WINDOWING_X11
    if (live->kind == GPU_X11) return (void *)(uintptr_t)live->window;
#endif
    return NULL;
}

// The live view's display (a wl_display* or an X11 Display*) and which of the two it is:
// 1 Wayland, 2 X11, 0 none.
void *gpu_ui_native_display(void) { return live ? live->display : NULL; }

int gpu_ui_native_kind(void) { return live ? live->kind : GPU_NONE; }

UI_NATIVE_SETUP(gpu) { ui_register_view("gpu", create, set); }
