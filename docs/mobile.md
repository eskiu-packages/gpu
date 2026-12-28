# iOS, Android and the desktop

Rendering into an [`eskiu-packages/ui`](https://github.com/eskiu-packages/ui) app with `<gpu/ui>`, and reading touches. The platform table is in the [docs index](README.md#platforms).

API reference: [`<gpu/ui>`](api.md#gpuui), [`<gpu/touch>`](api.md#gputouch).

## A game loop

A game holds its `Gpu` and `GpuSurface` while the surface lives and draws once per display
frame with eskiu-ui's `use_frame`, which runs while its first argument is true:

```eskiu
import <ui>;
import <gpu/ui>;
#ifndef __wasm__
import <gpu>;

Gpu gpu;
GpuSurface surface;
bool live = false;
#endif

void App() {
    *GpuTouches touches = use_gpu_touches();
    *Signal<bool> ready = use_signal<bool>(false);
    use_gpu_surface(void(uint32 w, uint32 h) {
#ifndef __wasm__
        if (live) { surface.release(); gpu.release(); live = false; }
        if (w != 0) {   // (0, 0): the surface went away (the app went to the background)
            gpu = gpu_open().value;
            surface = gpu_ui_surface(&gpu).value;
            live = true;
        }
#endif
        ready.set(w != 0);
    });
    use_frame(ready.get(), void(Tick tick) {
#ifndef __wasm__
        int n = touches.count();   // fingers down; touches.down has each one's id and position
        Result<GpuFrame, string> next = surface.frame();
        if (!next.ok) return;   // no frame this time
        GpuFrame frame = next.value;
        GpuPass pass = gpu.pass(frame.view, GpuColor{n > 0 ? 0.6 : 0.08, 0.08, 0.1, 1.0}, null);
        (void)pass.end();
        surface.present(&frame);
#endif
        touches.end_frame();
    });
    Column(Style{grow: 1}) {
        GpuView(Style{grow: 1});
        ButtonWith(Style{absolute: true, right: 24, bottom: 48}, "Attack") { /* ... */ }
    }
}
```

## Touches

A `GpuView` takes several fingers at once. `use_gpu_touch(fn(GpuTouch))` calls its handler
with each change: `id` (the same from down to up, reused by a later finger after that),
`phase` (`GPU_TOUCH_DOWN`, `GPU_TOUCH_MOVE`, `GPU_TOUCH_UP`, `GPU_TOUCH_CANCEL`), `x` and `y`
in pixels from the view's top left (the units of `use_gpu_surface`'s size) and `time` in
seconds. `use_gpu_touches()` keeps them as a `GpuTouches` for a game to read each frame:
`down` holds the fingers that are down in the order they went down (position, start position
and time, `began` for one that went down since the last frame), `released` those lifted or
cancelled since the last `end_frame`, so a tap between two frames is still seen. `find(id)`
gives one finger. When the surface goes away every finger is released as cancelled.
`<gpu/touch>` has the types and the state on their own, with no `<ui>` dependency.

Each finger goes to the view under it, so eskiu-ui controls placed over the `GpuView`
(`absolute` children after it) keep their own touches while other fingers move on the
view, and gestures elsewhere are unaffected. A finger that starts on the `GpuView` stays
its own even when it drags across a pan or scroll around it. Put a `GpuView` neither inside
a `Scroll` (iOS cancels its touches for the scroll) nor inside a `Pressable`.

## Loading faster on Android

Each render and compute pipeline a game makes is compiled by the GPU driver when it is made,
and a scene with a few hundred of them can spend seconds there at every start. On Android
(Vulkan) the driver can keep what it compiled in a file: name it with `gpu_set_pipeline_cache`
before the device opens, and write it with `Gpu_save_pipeline_cache` once the pipelines exist
and when the app goes to the background. The next start reads it and skips most of the work.

```eskiu
String path = String{};
path_join(&path, ui_data_dir(), "pipelines.bin");
gpu_set_pipeline_cache(path.data);
// ... the GpuView's surface opens the device, the game loads its scene ...
Gpu_save_pipeline_cache(&gpu);
```

A file from another GPU or driver version starts an empty cache, so an update of the phone's
drivers costs one slow start. On other platforms both calls do nothing (Metal and DirectX 12
keep their own caches), so the code needs no `#ifdef`. On Android the package links
wgpu-native's branch for Eskiu, which adds the cache calls (docs/dev/pipeline-cache.md).

## The desktop

On macOS (an `NSView` with a `CAMetalLayer`), Windows (a child window) and Linux (a Wayland
subsurface, or a child window under X11) `GpuView` draws as on a phone, with the same `use_gpu_surface` and `gpu_ui_surface`. The mouse comes as touches:
the left button is the finger with id 0 and the right one id 1, each from its press to its
release. `use_gpu_keys(fn(GpuKey))` gives the keyboard while a `GpuView` is mounted: `down`
and `name` (a letter or digit in lower case, or `space`, `tab`, `escape`, `return`,
`backspace`, the arrows `left` `right` `up` `down`, `shift`), the first press of a held key
only. When the window loses the keyboard, the keys that were down come up. A text field being
typed in keeps its keys, and so do shortcuts (Command on macOS,
Control, Alt or Super on Linux); Escape reaches the host as well.

On Linux the surface sits above the window's own drawing, so ui views laid over a `GpuView`
are hidden under it there: put a game's controls beside it, or draw them in the frame. The
package's `ui.toml` links `wayland-client` and `X11` (`[linux] libs`).

On the web `GpuView` is an empty box and `use_gpu_surface` never fires, so the same app
builds there; `gpu_ui_surface` exists where `GpuView` draws, so rendering code sits under
`#ifndef __wasm__`.
