# Changelog

All notable changes to this package are documented in this file. The format is based on
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

### Added

- Models compressed with Draco (`KHR_draco_mesh_compression`). `<gpu/draco>` also decodes a mesh on its own, with `draco_decode`: 240,000 triangles take about 0.08 s (Apple M4 Pro).
- `Gltf_decode_images`: a model's pictures decoded ahead, on any thread, which `Gpu_model` uses.
- `Gpu_model_with` and `GpuModelOptions`: a model drawn with another depth format or into a multisampled target. `GpuModel.exposure` and `GpuModel.tone` (`GPU_TONE_NEUTRAL`, `GPU_TONE_ACES`) adjust the lit colors.
- `GpuPipelineDesc.front_face`.
- `GpuYuvDraw.zoom` enlarges a camera picture about its center.
- `Gpu_take_error` gives the errors the GPU reports after the call that caused them, and `Gpu_lost` tells that the device is gone.
- Point, spot and directional lights in `GpuModel.lights`, up to 8 a draw. `Gltf.lights` and `Gltf.cameras` hold those of the file (`KHR_lights_punctual`); `GpuModelOptions.file_lights` draws with them and `GpuModel_file_camera` gives a camera.
- `Gpu_indices16` and `GpuPass_draw_indexed_range` (a range of indices and a base vertex). `GpuModel` keeps its indices in 16 bits when they fit.
- `GpuModel.texture_error` says which texture could not be loaded and why, and `GpuModelOptions.max_image_pixels` limits their size.
- `tools/fuzz`: damaged files for every loader, under AddressSanitizer.
- `GpuSurface_set_present_mode`, `GpuSurface_drop` and `GpuEncoder_release` (a recording that is not submitted).

### Changed

- `GpuModel` keeps its bind groups and sends a node again only when it moved. With 2,001 still nodes, `update` went from 5.7 to 0.45 ms and `draw` from 4.9 to 0.06 ms (Apple M4 Pro). A skin's matrices are sent once per frame, not once per primitive.
- `GpuModel` draws, and `Gltf_bounds` measures, only the nodes of the default scene (`Gltf.roots`). A node added by hand needs its index in `roots`.
- `GpuModel` writes linear light to float targets such as RGBA16Float, without cutting it at 1; it encoded sRGB there.
- `NnProgram_run` returns the first error of the operations recorded. They were printed, and the program ran without them.
- `NnGraph_backward` fails when shapes do not match, when the loss is not a `cross_entropy` or an `mse`, and when it is called twice; `NnProgram_run` when `matvec` gets columns it would leave out or `attention` more than 4096 positions. They gave wrong numbers.
- A glTF that names a buffer or an image by an absolute path does not read it.
- `mat4_look_at` works when the camera looks along `up`.
- `use_gpu_keys` releases the keys that are down when the window or the view loses the keyboard.
- An OBJ file with many objects loads with less memory: 20,000 went from 473 to 51 MB.

### Fixed

- A surface no longer ends the program when it is configured with a size of 0 (a minimized window) or over the GPU's limit, asked for a frame before it is configured, or left with a frame that was not presented. `GpuSurface_frame` configures an outdated surface again by itself.
- `NnGraph_backward` trained with every loss declared before the one it was given, not only with that one.
- `NnGraph_adam_with` with `beta1` 0 and another `beta2` ran plain gradient descent.
- `Gltf_bounds` of a mesh with normalized integer positions was thousands of times too large, and with it the camera and the shadows that fit the model.
- The normal map on the back of a double-sided material with tangents was mirrored.
- In a browser, an answer from the GPU that came after its one minute limit, or an animation frame of a hidden page, wrote over freed memory.
- `SafetensorsWriter_save` fails when the disk is full, and writes any tensor name correctly.
- A node with a mirrored scale is drawn right side out.
- Damaged or hostile files give an error where they could crash or take gigabytes: sizes in `.hdr`, JPEG, KTX2, sparse glTF accessors, glTF animation weights and safetensors, glTF primitives that repeat a large accessor, and nesting in GGUF and `.vrx` files.
- Running out of GPU memory in `Gpu_buffer` or a texture is an `Err`.
- `Gltf_bounds` measures a skinned mesh where it is drawn, without its own node's transform.
- `<gpu/ui>` on iOS sends the end of the surface when the view leaves the window, as the other hosts do. On Windows, a button held when another window takes the mouse is cancelled.
- Memory leaks when a glTF mesh or a model's buffers fail to load.

## [0.8.2] - 2026-12-25

### Added

- `gpu_open_on(backend)` opens the GPU on one backend (Vulkan, DirectX 12, Metal, OpenGL).

### Changed

- On Windows `gpu_open` takes DirectX 12 when a real GPU has it, before Vulkan and OpenGL: it scales a surface smaller than its window. DirectX 12 has no `f16` or subgroups without `dxcompiler.dll` next to the program, so one that computes may want `gpu_open_on(WGPUBackendType_Vulkan)`; `Gpu_vulkan_handles` and `Gpu_texture_from_vulkan` need it.
- Pipelines and compute kernels release their shader module as soon as they are made, so a program no longer keeps every parsed shader in memory. It takes effect on Android, whose wgpu-native (`eskiu-packages/wgpu-native`, v29.0.1.1-eskiu.2) no longer holds the module in the pipeline either: 200 pipelines and 50 kernels with large shaders went from 884 to 243 MB (measured on macOS with that build). `GpuPipeline.module` and `GpuKernel.module` are null after creation.
- A glTF's animation samplers that read their key times from one accessor share one copy of them.

### Fixed

- On wgpu's OpenGL backend, a texture made with `array: true` and one layer reads as an array. A shader got nothing from it, and a scene with one shadow map was drawn all in shadow.
- A `.vrx` mesh with indices but no vertices is skipped; the loader read past its (empty) positions.

## [0.8.1]

### Added

- `<gpu/ui>` on macOS and Windows: `GpuView` draws there (a `CAMetalLayer` view, a child window) with the same `use_gpu_surface` and `gpu_ui_surface`; the mouse's buttons come as touches (left id 0, right id 1) and `use_gpu_keys` gives the keyboard (`GpuKey`). The package's `ui.toml` links Metal on macOS.
- `<gpu/ui>` on Linux (the GTK 4 host): `GpuView` is a Wayland subsurface or an X11 child window over the view's area, with the mouse and keys as on macOS and Windows. ui views laid over it are hidden under it there. The package's `ui.toml` links `wayland-client` and `X11`.
- `gpu_set_pipeline_cache` and `Gpu_save_pipeline_cache`: on Android the Vulkan driver keeps the pipelines it compiled in a file, so the next start skips compiling them again (`docs/mobile.md`). They do nothing on other platforms.

### Changed

- `gpu_ui_surface` and the rest of `<gpu/ui>`'s native side exist everywhere but the web: code that renders into a `GpuView` sits under `#ifndef __wasm__`.
- Android links wgpu-native's branch for Eskiu (`eskiu-packages/wgpu-native`, release `v29.0.1.1-eskiu.1`), which is wgpu-native 29.0.1.1 with the pipeline cache calls.

### Fixed

- Skinned models no longer stretch on Adreno GPUs (seen on an Adreno 613 with Vulkan): the model shader reads the joint storage buffer as `vec4` columns, which those drivers misread as an array of `mat4x4`. The buffer layout is unchanged, and the `Gpu_joints` docs show the same form for your own shaders.

## [0.8.0]

### Added

- `gpu_counts()` and `GpuCounts`: the live buffers, textures (with their bytes), render and compute pipelines, bind groups and samplers made through the package, to find what grows between two readings; `GpuTexture_bytes`. `docs/profiling.md` describes them.
- `GpuTimer` (`Gpu_timer`, `GpuEncoder_time`, `GpuTimer_poll`): the GPU time of a frame and of each of its render passes from timestamp queries, read back without waiting. `gpu_open` asks for timestamp queries when the adapter has them (`Gpu.timestamps`); Metal, Vulkan and DirectX 12 through wgpu-native have them, WebGL2 does not.

## [0.7.2]

### Added

- `GpuPipelineDesc.color_write_mask` and `GpuColorTarget.color_write_mask`: the color channels a draw writes (`WGPUColorWriteMask_Red | ..._Alpha`); 0 writes all of them, as before.

## [0.7.1]

### Changed

- The package moved to the eskiu-packages organization (github.com/eskiu-packages/gpu); the old URL redirects. No API change.

## [0.7.0]

### Added

- `<gpu/vrx>`: ViroReact's `.vrx` models (FBX files converted by Viro's ViroFBX tool) into a
  `Gltf`, so `<gpu/model>` and `<scene>` draw and animate them: `vrx_load`, `vrx_parse`, and
  `model_load` for a `.vrx` name. Nodes, interleaved geometry with an index list per
  material, Viro's lighting models as metallic-roughness materials (separate roughness and
  metalness maps joined into one texture), skins with Viro's bind matrices, skeletal and
  keyframe animations merged by name. `docs/models.md` describes the mapping.
- KTX 1 files in `<gpu/ktx2>`: `ktx1_decode` reads one into a `Ktx2` (OpenGL internal
  formats mapped to Vulkan ones: RGBA8, R8, RG8, float formats, ETC1 as ETC2 RGB8, ETC2/EAC,
  BC1 to BC5, BC7, ASTC), so `Gpu_ktx2` uploads it; `ktx_load` and `ktx_decode` take either
  version and `ktx_is_ktx` tells a KTX file. `<gpu/model>` uploads a KTX image as it is.
- `tests/vrx.esk` with `tests/data/quad.vrx` from `tools/gen_test_vrx.py`, and
  `tests/data/object_star_anim.vrx` from ViroReact's sample app (MIT, Viro Media and the
  Viro Community).
- `<gpu/external>`: textures made outside wgpu and the device's Vulkan objects, for headset
  compositors. `Gpu_texture_from_metal` wraps a Metal texture (CompositorServices' color and
  depth drawables on visionOS); the Vulkan calls import a `VkImage` (an OpenXR swapchain
  image on Quest) and give the instance, physical device, device and queue an OpenXR session
  binds to. These calls come from wgpu-native's branch for Eskiu, not in the upstream
  libraries, so only a program that imports `<gpu/external>` needs that build.

### Fixed

- `HdrBitmap_to_half` keeps values within half's finite range: a sun brighter than 65504 in
  an HDR environment became infinite and turned the lighting made from it into NaN.

### Changed

- The larger modules keep their parts in private directories (`src/_render/`,
  `src/_gltf/`, ...), and `examples/llama2` is split by topic. No API change; the package
  still needs Eskiu 0.15.1, and 0.16.0 for a visionOS build.

## [0.6.0]

### Added

- `eskiu.toml` lists `web/gpu-naga.wasm` in `[web] assets`, so a web build with Eskiu 0.15.1
  or newer copies it beside the page. The package now needs Eskiu 0.15.1: older compilers
  reject the `[web]` table.
- Gamepads in `<gpu/window>`: `window_open` starts SDL's gamepad system and opens each pad
  as it is connected. `WINDOW_PAD_ADDED`, `WINDOW_PAD_REMOVED`, `WINDOW_PAD_DOWN`,
  `WINDOW_PAD_UP` and `WINDOW_PAD_AXIS` events (`WindowEvent.pad`, `axis`, `value`); SDL's
  standard layout as `PAD_` buttons and `PAD_AXIS_` axes; `Window_pad_state` (one pad, or
  `PAD_ANY` for all of them together) into a `PadState` with `held`, with a radial stick
  deadzone (`Window_set_pad_deadzone`); `Window_pad_count`, `Window_pad_id`,
  `Window_pad_name` and `Window_pad_rumble`.
- Touch in `<gpu/window>`: fingers and pens come as `WINDOW_TOUCH` events with a `GpuTouch`
  (`WindowEvent.touch`: small reused ids, pixels, seconds), as on a mobile `GpuView`, for a
  `GpuTouches`. `Window_set_mouse_touch` turns the left mouse button into a finger; mouse
  events the system makes from a finger have `WindowEvent.from_touch` set.
- `docs/input.md`: events, the gamepad layout against Xbox, PlayStation and Switch pads,
  the deadzone, rumble, touch, and the names of the Rust `gilrs` crate.
- `tools/sdl3_prebuilt.sh` and the `SDL3 prebuilt` workflow: SDL 3.4.18 archives for macOS
  (arm64, x86-64), Linux (x86-64, arm64) and Windows x86-64, with SDL's zlib license,
  published as the release `sdl3-3.4.18` of this repository; `eskiu.toml` names them in a
  `[native.SDL3]` table, so a build fetches SDL3 with no `-L`.
- `tests/window_input.esk`: pads through SDL's virtual joystick and fingers through pushed
  events, under SDL's dummy video driver (no display, no device).
- A WebGL2 backend for browsers without WebGPU (Firefox, Safari before 26, WebKitGTK):
  `gpu_open` asks the browser's WebGPU first and falls back to it when `navigator.gpu` is
  missing or gives no adapter, and `Gpu.webgl2` says so. `<gpu/render>`, `<gpu/model>`,
  `<gpu/ibl>` and `<gpu/yuv>` run on it unchanged, WGSL included, with the same pixels as the
  browser's WebGPU on the same GPU; compute, storage buffers and the other limits are listed
  in `docs/web.md`. It is the WebGPU JavaScript API over WebGL2 (`web/webgl2.js`, embedded in
  `src/webgl2.esk` by `tools/gen_webgl2.py`) with `web/gpu-naga.wasm` translating WGSL to
  GLSL ES 3.00 (built from `tools/naga-wasm` by `tools/naga_wasm.sh`). `Module.gpuBackend`
  picks a backend and `Module.gpuNagaUrl` places the translator.
- `tools/web_run.mjs`: runs a program built for the web in headless Chrome, Chromium or Brave,
  with WebGPU on, off or without an adapter, and returns its exit code; `--shot` saves the
  canvas.
- `tools/render_scenes.esk` and `tools/compare_scenes.py`: the same scenes rendered on two
  backends, compared pixel by pixel.
- `THIRD_PARTY_NOTICES.md`: the licenses of naga and the crates built into
  `web/gpu-naga.wasm`, and of SDL3 in the prebuilt archives.

### Changed

- `window_open` asks for a Metal view only under SDL's Cocoa driver, so the window also opens
  under the offscreen and dummy drivers on macOS.
- CI builds SDL3 with `tools/sdl3_prebuilt.sh` on Linux and installs it on Windows for the
  window test.
- `GpuModel` keeps joints in a uniform array (256 per skin) and morph targets in an
  RGBA32Float texture on WebGL2; on WebGPU it still uses storage buffers.
- The IBL prefilter shader computes its mip count and bit reversal itself (no
  `textureNumLevels` or `reverseBits`, which GLSL ES 3.00 lacks); the results are the same.
- `tests/render_api.esk` uses `Gpu_joints_uniform` and `tests/render_targets.esk` skips its
  two-sampler and sRGB-view cases when the device is WebGL2.

### Fixed

- Mouse positions and motion in `WindowEvent` are pixels of the drawable, as documented, on a
  high-density display too (they were SDL's points).

## [0.5.0]

### Added

- Stencil in `<gpu/render>`: `GpuStencilFace` and `GpuPipelineDesc.stencil_front`,
  `stencil_back`, `stencil_read_mask`, `stencil_write_mask`; `GpuPassOptions.stencil_clear`
  and `stencil_load`; `GpuPass_set_stencil_reference`; `Gpu_depth_stencil`
  (Depth24PlusStencil8), and Depth32FloatStencil8 when the device has it
  (`Gpu.depth32_stencil8`). Passes set stencil ops only for formats with a stencil.
- Multisampling: `GpuPipelineDesc.samples`, `Gpu_target_msaa` for color and depth
  attachments, `GpuTexture.samples`, and `GpuPassOptions.resolve` and `discard`.
- Multitouch on the mobile `GpuView` (`<gpu/ui>`): `use_gpu_touch(fn(GpuTouch))` gets each
  finger's down, move, up and cancel with a stable id and its position in the view's pixels;
  `use_gpu_touches()` keeps the fingers that are down (`GpuTouches`) for a `use_frame`
  handler to read. Android sends every pointer of a `MotionEvent`, iOS enables
  `multipleTouchEnabled`. Controls over the view keep their own touches.
- `<gpu/touch>`: `GpuTouch`, `GpuTouches` and the touch payload parser, without `<ui>`.
- Several render targets: `GpuColorTarget` and `GpuPipelineDesc.targets`/`target_count` (a
  format and blending per target, up to 8); `GpuColorAttachment` and
  `GpuPassOptions.colors`/`color_count` (clear, load, resolve and discard per attachment). A
  pipeline that disagrees with the pass's attachments is an `Err` from `end()` or `submit()`.
- Layered textures: `GpuTextureDesc` and `Gpu_texture_with` (2D arrays, cube maps and cube
  arrays, mip levels, usage, view formats); `GpuTexture.layers`, `dimension` and `usage`;
  `GpuTextureView` from `GpuTexture_view_level` (one layer or face and mip level, to render
  into), `view_with` (`GpuViewDesc`) and `view_as`; `GpuBindGroup_view` and
  `GpuPipeline_bind_view`; `GpuTexture_write_level` and `read_level`; `gpu_mip_count`.
  `GpuBindLayout_texture` takes an optional view dimension (2D, 2DArray, Cube).
- `GpuTexture_generate_mips`: mip levels made on the GPU (a render pass per level and layer,
  box filter, linear light for sRGB) for 2D, array and cube textures in renderable float and
  normalized formats.
- Shadow maps: `GpuSamplerOptions.compare` (comparison samplers, PCF with linear filtering),
  `Gpu_depth_texture` (sampled as `texture_depth_2d` or `texture_depth_2d_array`),
  depth-only pipelines (a null `GpuPipelineDesc.fragment`), passes with no color attachment
  (a null target), and `GpuPassOptions.depth_view` for one layer of a depth array.
- Device features: `gpu_open` turns on `float32-filterable`, `texture-compression-bc`, `-etc2`
  and `-astc` when the adapter has them (`Gpu.float32_filterable`, `bc`, `etc2`, `astc`);
  block-compressed textures are made with `Gpu_texture_with` and filled with `write_level`.
- `<gpu/ktx2>`: `ktx2_load`, `ktx2_decode` and `Ktx2` (2D, array and cube KTX2 files with mip
  levels, BC, ETC2/EAC, ASTC and uncompressed formats; Basis Universal and supercompressed
  files are rejected), uploaded by `Gpu_ktx2`; `gpu_vk_format`.
- Radiance `.hdr` decoding in `<gpu/image>`: `hdr_load`, `hdr_decode`, `HdrBitmap`
  (`to_half` for RGBA16Float) and `image_f16`.
- sRGB and linear views: `gpu_srgb_format`, `gpu_linear_format`, texture `view_formats` with
  `view_as`, and `GpuSurface_configure_with` (a surface view format) with `GpuFrame.alt_view`.
- Morph targets: `<gpu/gltf>` reads each primitive's `targets` (`GltfPrimitive.target_count`,
  `target_positions`, `target_normals`, `target_tangents`), the mesh's default weights
  (`GltfMesh.weights`) and each node's (`GltfNode.weights`); `Gltf_animate` samples `weights`
  channels (`GltfAnimSampler.value_count`); `Gltf_set_weights`. `<gpu/model>` applies them on
  the GPU before skinning, and `GpuModel_set_weights` uploads a node's weights at once.
- `<gpu/ibl>`: `Gpu_ibl` and `Gpu_ibl_texture` turn an equirectangular HDR image into an
  environment cube, a diffuse irradiance cube, a GGX prefiltered specular cube (a roughness per
  mip level) and the split-sum BRDF table, all with render passes (`GpuIbl`, `GpuIblOptions`,
  `GpuIbl_max_lod`); `Gpu_brdf_lut` makes the table alone. `GpuModel_set_ibl` lights a model
  with it instead of the hemisphere ambient.
- Shadows in `<gpu/model>` (opt-in): `GpuModel_enable_shadows` with `GpuShadowOptions` (map
  size, depth, normal and slope bias, light box), `GpuModel_render_shadows` and
  `render_shadows_in` (an orthographic shadow map from `GpuModel.light`, 3x3 PCF), and
  `GpuModel_disable_shadows`.
- Image decoding options in `<gpu/image>`: `ImageOptions` (`max_pixels`, `orient`),
  `image_decode_with`, `image_load_with`, `jpeg_decode_with`, `png_decode_with` and
  `IMAGE_MAX_PIXELS`; the JPEG EXIF orientation (`image_orientation`, `jpeg_orientation`, both
  TIFF byte orders) and `Bitmap_orient`.
- WebGPU in a browser (`wasm32-unknown-emscripten`, through Emscripten's `emdawnwebgpu`
  port): the same API, with each wait for the GPU suspending the program under `-sJSPI` or
  `-sASYNCIFY`. `Gpu_surface_canvas` draws into an HTML canvas, `GpuSurface_present` waits for
  the browser's next animation frame, and `<gpu/window>` maps to the page's canvas and events,
  so the triangle, cube and model examples run in a page unchanged. `<gpu/raw>` has a section
  generated from emdawnwebgpu's `webgpu.h` (`tools/gen.py --web`, checked by
  `tools/layout_check.sh --web`). Guide: `docs/web.md`.
- glTF: `KHR_texture_transform` is applied (offset, rotation and scale per texture, its
  `texCoord`), `KHR_node_visibility` hides a node and its descendants, and
  `KHR_animation_pointer` channels drive node visibility and transforms and material factors
  and texture transforms (`GltfAnimChannel.material`/`slot`, `Gltf.material_version`). Checked
  against Khronos's TextureTransformMultiTest, NodeVisibilityTest, CubeVisibility and
  AnimatedColorsCube, and character models that use all three.
- `<gpu/yuv>`: camera and video frames on the GPU. `Gpu_yuv` and `GpuYuv_upload` put a
  frame's planes in textures as they are (Y as R8, interleaved chroma as RG8, separate U and V
  as R8, uploaded with the frame's row stride; a plane is repacked on the CPU only when no
  texture format reads it in place), `GpuYuv_draw` converts to RGB in a shader (BT.601 or
  BT.709, full or limited range; an sRGB target stores the same bytes) into a rectangle of a
  pass (one with a depth attachment too, as a background under a 3D scene: it passes every
  depth test and writes no depth), stretched, contained or covering it, turned upright by the frame's rotation and
  optionally mirrored, and `GpuYuv_to_rgba` renders it into an RGBA8 texture. `GpuYuvImage`
  has the layout of ui-camera's `CameraFrame` and video's `VideoFrame` (NV12, NV21, I420,
  three planes with any pixel stride, RGBA). Guide: `docs/yuv.md`.

### Fixed

- Reading back a texture that cannot be copied (such as a multisampled one) returns an `Err`
  instead of aborting in wgpu-native.

## [0.4.0]

### Added

- `<gpu/render>`: `GpuBindLayout` (`Gpu_bind_layout`, `uniform`, `storage`, `texture` with a
  sample type, `sampler` with a binding type such as `NonFiltering`, `group`) and
  `GpuBindGroup` (`buffer`, `texture`, `sampler`), listed per `@group` in
  `GpuPipelineDesc.groups` and set with `GpuPass_set_group(index, &group)`. A group is made on
  first use and kept until a binding changes.
- `GpuEncoder` (`Gpu_encoder`, `pass`, `pass_with`, `submit`): several passes in one command
  encoder and one submission per frame.
- `GpuPassOptions` and `Gpu_pass_with`: clear or load per attachment (color and depth).
- `GpuPipelineDesc` fields: `blend_mode` (`GpuBlend`: `GPU_BLEND_NONE`, `ALPHA`,
  `PREMULTIPLIED`, `ADDITIVE`, `MULTIPLY`, `CONSTANT`), `blend_state` (any `WGPUBlendState`),
  `no_color_write`, `depth_format` (`Depth24Plus` or `Depth32Float`), `depth_compare`,
  `depth_bias`, `depth_bias_slope`, and `layouts`/`layout_count` for up to 8 vertex buffers.
- `GpuVertexLayout.step` (per-vertex or per-instance) and `GpuVertexLayout.location` (the
  first shader location of its attributes).
- `GpuPass_set_vertices`, `GpuPass_draw_range` (first vertex and first instance),
  `GpuPass_set_scissor`, `GpuPass_set_viewport`, `GpuPass_set_blend_constant`.
- `GpuTexture_write_region` for sub-rectangle updates and `Gpu_target_with` for render targets
  in other formats.
- `GpuTexture_read_async` and `GpuReadback` (`ready`, `take`, `release`): a texture readback
  that does not block the frame.
- `<gpu/model>`: `GpuJoints` (`Gpu_joints`, `Gpu_joints_uniform`, `update`, `release`), a
  skin's joint matrices in a storage or uniform buffer for skinning in user shaders.
- `tests/render_api.esk` with golden images in `tests/data/render_*.rgba`.

### Changed

- The bind group made from `GpuPipeline_bind`, `bind_texture` and `bind_sampler` belongs to
  the pipeline and is reused until a binding changes, instead of one per draw released at the
  end of the pass. Resources bound to a pipeline stay alive until they are rebound or the
  pipeline is released; after replacing a bound resource, call `bind` again (a draw without it
  uses the old resource instead of failing).
- `GpuPass_end` checks the pass for validation errors before submitting, and returns them
  without submitting the invalid commands (wgpu-native aborted the program on those).
- `GpuTexture_read` copies the texel size of the texture's format instead of 4 bytes.
