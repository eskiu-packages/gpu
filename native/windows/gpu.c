// <gpu/ui> on Windows: a child window the GPU draws into through a Win32 surface, for
// NativeView("gpu"). On the "gpu" channel it sends "resize W H" and "destroy" as the mobile
// views do, the mouse as touches ("touch TIME_MS 1 ID PHASE X Y", <gpu/touch>: the left
// button is id 0, the right one id 1) and the keyboard as "key down NAME" and "key up NAME"
// (use_gpu_keys). The client area is in pixels, as the surface.
#include <windows.h>
#include <windowsx.h>
#include <stdio.h>
#include "ui_native.h"

static HWND live_view;
static int live_width, live_height;
static const wchar_t GPU_VIEW_CLASS[] = L"EskiuGpuView";

static void gpu_view_resize(HWND view) {
    RECT r;
    GetClientRect(view, &r);
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0 || (view == live_view && w == live_width && h == live_height)) return;
    live_width = w;
    live_height = h;
    live_view = view;
    char payload[48];
    snprintf(payload, sizeof(payload), "resize %d %d", w, h);
    ui_native_emit("gpu", payload);
}

// One button as a touch: id 0 the left button, 1 the right.
static void gpu_view_touch(LPARAM lp, int ident, int phase) {
    char payload[96];
    snprintf(payload, sizeof(payload), "touch %lu 1 %d %d %d %d", (unsigned long)GetTickCount(), ident, phase, GET_X_LPARAM(lp),
             GET_Y_LPARAM(lp));
    ui_native_emit("gpu", payload);
}

// A key's name: a letter or digit in lower case, or a word for the others; NULL for the rest.
static const char *gpu_key_name(WPARAM key, char *letter) {
    switch (key) {
    case VK_SPACE: return "space";
    case VK_TAB: return "tab";
    case VK_ESCAPE: return "escape";
    case VK_RETURN: return "return";
    case VK_BACK: return "backspace";
    case VK_LEFT: return "left";
    case VK_RIGHT: return "right";
    case VK_DOWN: return "down";
    case VK_UP: return "up";
    case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT: return "shift";
    default: break;
    }
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')) {
        letter[0] = (char)(key >= 'A' && key <= 'Z' ? key - 'A' + 'a' : key);
        letter[1] = 0;
        return letter;
    }
    return NULL;
}

static void gpu_view_key(WPARAM key, LPARAM lp, int down) {
    if (down && (lp & (1 << 30))) return; // held: the first press only
    char letter[2];
    const char *name = gpu_key_name(key, letter);
    if (!name) return;
    char payload[32];
    snprintf(payload, sizeof(payload), "key %s %s", down ? "down" : "up", name);
    ui_native_emit("gpu", payload);
}

// The buttons down, bit 0 the left one and bit 1 the right.
static int gpu_buttons;

static void gpu_view_button(HWND view, LPARAM lp, int ident, int down) {
    if (down) {
        SetFocus(view);
        SetCapture(view);
        gpu_buttons |= 1 << ident;
        gpu_view_touch(lp, ident, 0);
        return;
    }
    if (!(gpu_buttons & (1 << ident))) return;
    gpu_buttons &= ~(1 << ident);
    gpu_view_touch(lp, ident, 2);
    if (!gpu_buttons) ReleaseCapture();
}

// Another window took the mouse: the buttons down are cancelled.
static void gpu_view_uncapture(HWND view) {
    POINT at;
    GetCursorPos(&at);
    ScreenToClient(view, &at);
    int down = gpu_buttons;
    gpu_buttons = 0;
    for (int i = 0; i < 2; i++)
        if (down & (1 << i)) gpu_view_touch(MAKELPARAM(at.x, at.y), i, 3);
}

static LRESULT CALLBACK gpu_view_proc(HWND view, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_SIZE: gpu_view_resize(view); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: ValidateRect(view, NULL); return 0;
    case WM_LBUTTONDOWN: gpu_view_button(view, lp, 0, 1); return 0;
    case WM_RBUTTONDOWN: gpu_view_button(view, lp, 1, 1); return 0;
    case WM_MOUSEMOVE:
        if (gpu_buttons & 1) gpu_view_touch(lp, 0, 1);
        if (gpu_buttons & 2) gpu_view_touch(lp, 1, 1);
        return 0;
    case WM_LBUTTONUP: gpu_view_button(view, lp, 0, 0); return 0;
    case WM_RBUTTONUP: gpu_view_button(view, lp, 1, 0); return 0;
    case WM_CAPTURECHANGED: if ((HWND)lp != view) gpu_view_uncapture(view); return 0;
    case WM_KILLFOCUS: ui_native_emit("gpu", "blur"); return 0;
    case WM_GETDLGCODE: return DLGC_WANTALLKEYS | DLGC_WANTARROWS | DLGC_WANTTAB;
    case WM_KEYDOWN: case WM_SYSKEYDOWN: gpu_view_key(wp, lp, 1); return 0;
    case WM_KEYUP: case WM_SYSKEYUP: gpu_view_key(wp, lp, 0); return 0;
    case WM_DESTROY:
        if (live_view == view) {
            live_view = NULL;
            live_width = live_height = 0;
            ui_native_emit("gpu", "destroy");
        }
        return 0;
    default: return DefWindowProcW(view, msg, wp, lp);
    }
}

static HWND gpu_view_create(HWND parent, UiViewEmitter *emitter) {
    (void)emitter;
    HWND view = CreateWindowExW(0, GPU_VIEW_CLASS, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_TABSTOP, 0, 0, 1, 1, parent, NULL,
                                GetModuleHandleW(NULL), NULL);
    live_view = view;
    live_width = live_height = 0;
    return view;
}

static void gpu_view_set(HWND view, const char *name, const char *value) {
    (void)view;
    (void)name;
    (void)value;
}

void *gpu_ui_native_handle(int *width, int *height) {
    if (!live_view || live_width <= 0 || live_height <= 0) {
        if (width) *width = 0;
        if (height) *height = 0;
        return NULL;
    }
    if (width) *width = live_width;
    if (height) *height = live_height;
    return (void *)live_view;
}

void *gpu_ui_native_instance(void) {
    return (void *)GetModuleHandleW(NULL);
}

UI_NATIVE_SETUP(gpu) {
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = gpu_view_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.lpszClassName = GPU_VIEW_CLASS;
    RegisterClassW(&wc);
    ui_register_view("gpu", gpu_view_create, gpu_view_set);
}
