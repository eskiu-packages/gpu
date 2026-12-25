# Pipeline cache on Android

## Problem

A game made with scene compiles 353 render pipelines at every start and keeps none of it:
wgpu-native passes `cache: None` to wgpu-core when it creates a pipeline, so the Vulkan
driver compiles every shader again on each launch. On a phone (an Adreno 613) that is most of
the loading time. Vulkan can keep compiled pipelines (`VkPipelineCache`), and wgpu-core
exposes that (`Features::PIPELINE_CACHE`, `device_create_pipeline_cache`,
`pipeline_cache_get_data`), but the C API has no way to make one or hand it to a pipeline.
Upstream wgpu-native's `trunk` lacks it too: it recognizes `WGPUNativeFeature_PipelineCache`
and still passes `cache: None`.

## Constraints

- Programs that do not use the cache link upstream wgpu-native as today.
- scene, ui and every other caller of `gpu_open` stay unchanged: they make their pipelines
  through the device, not through a descriptor field they would have to fill.
- A cache file from another GPU or driver version must never crash or break rendering.
- Only Vulkan has a pipeline cache in wgpu; on Metal and DirectX 12 the driver keeps its own.

## Proposal

**wgpu-native, Eskiu's branch** (eskiu-packages/wgpu-native, branch `eskiu`, now public), four
calls in `ffi/wgpu.h`:

```c
WGPUPipelineCache wgpuDeviceCreatePipelineCache(WGPUDevice device, void const *data, size_t size);
size_t wgpuPipelineCacheGetData(WGPUPipelineCache cache, void *out, size_t capacity);
void wgpuPipelineCacheRelease(WGPUPipelineCache cache);
void wgpuDeviceSetPipelineCache(WGPUDevice device, WGPUPipelineCache cache);
```

- `wgpuDeviceCreatePipelineCache` makes a cache from the bytes an earlier run saved, or an
  empty one for null data; it uses wgpu-core's `fallback: true`, so data whose header does not
  match this adapter and driver (wgpu-core checks it) gives an empty cache. Null when the device
  was made without `WGPUNativeFeature_PipelineCache`.
- `wgpuPipelineCacheGetData` returns the size of the cache's data and copies it to `out` when
  `capacity` is enough (call it once with 0 to get the size). 0 when there is none.
- `wgpuDeviceSetPipelineCache` makes every later render and compute pipeline of the device use
  the cache (null stops it). The device keeps a reference, so releasing the cache afterwards is
  fine.

**gpu**:

- `gpu_open` asks for `WGPUNativeFeature_PipelineCache` on Android when the adapter has it.
- `gpu_set_pipeline_cache(path)` (before `gpu_open`) names the file; `gpu_open` then reads it,
  makes the cache and sets it on the device. A missing or unreadable file starts empty.
- `Gpu_save_pipeline_cache(*Gpu)` writes the cache's data to that file (through a temporary
  file and a rename, so a crash mid-write leaves the old one). The app calls it once its
  pipelines exist (after loading) and when it goes to the background.
- On every other platform both calls do nothing and `Gpu_save_pipeline_cache` returns false,
  so a program can call them everywhere.
- `[native.wgpu_native]` points Android arm64 and x86-64 at the fork's release, built the way
  gfx-rs packs theirs (`include/webgpu/`, `lib/libwgpu_native.a` and `.so`).

**scene**: nothing; its pipelines come from the same device.

## Steps

1. The fork: the four calls, a release `v29.0.1.1-eskiu.1` with Android arm64 and x86-64.
2. gpu: the feature request, the two calls, the Android URLs, docs and a test.
3. The game sets the path to its data folder and saves after loading; measure the second start.

## Open questions

- Whether the Android drivers in use return useful cache data (some return little): measured
  in step 3 on the Adreno 613 and a Mali.
- Linux and Windows on Vulkan would profit too; they keep upstream wgpu-native until there is a
  need, which would mean building and publishing the fork for them.
