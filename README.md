# Violet
Vulkan 1.3 Graphics & Tools Engine

Cross-platform C++20 engine built on SDL3, Volk, VMA, glslang, and TinyBVH. This project has been assisted by Google's "4 Hydrogen - Everyday help", but the core consists primarily of code ported from my prior engines, specifically Prometheus and jbDE. The straightforward build process and ease of setup for a new project or experiment shares the same goal as both of these engines.

## Basic Engine Subsystems & Interfaces

### Support for Template Application (`src/engine.h` + `engineBase_t`)
* **Application-Supplied Init+Main Loop+... Functions:** Inherit from `engineBase_t` and override `onInit()`, `onUpdate( float dt )`, `onRecord( VkCommandBuffer cmd )`, and `onShutdown()`.
* **Core Render Targets:** Provides `drawImage` (`R16G16B16A16_SFLOAT`), `depthImage` (`D32_SFLOAT`), `pickImage` (`R32_UINT`) for mouse-click picking, and `accumImage` (`R32G32B32A32_SFLOAT`).
* **Core Controls:** `F8` profiles a single frame (needs work), `F9` saves a timestamped PNG capture from the `drawImage` to `captures/`, `F10`/`F12` toggles the drop-down console, `F11` toggles fullscreen, and `Shift+Y` hot-reloads all shaders.

### Vulkan Pipeline Abstraction & Setup for Bindless Resources (`src/vk/`)
* **Pipeline Manager (`pipelineManager_t`):** Register compute (`computeConfig_t`) or graphics (`rasterConfig_t`) passes from a config struct via `pipelines.add( cfg )` and invoke them with `pipe->invoke( cmd, device, descriptors, seed, frame )`.
* **Bindless Registry (`bindlessRegistry_t` & `textureManager_t`):** Global `set = 0` descriptor table for sampled textures (`textures.loadPNG(...)` / `textures.uploadRGBA8(...)`), storage images, and 6 default texture samplers for different filtering schema.
* **GLSL Hot Reload (`shaderCompiler_t`):** Compiles `.vert`, `.frag`, and `.comp` shaders to SPIR-V at startup and on `reloadShaders` with `#include` support (`shaders/include/`).

### Layered Text Rendering/UI System (`src/textRenderer.h` + `textRenderer_t`) w/ Win98-Style Windows (`src/win98Gui.h` + `win98Manager_t`)
* **UI Z-Ordering Scheme (`zOrder`):** Every `textLayer_t` carries an integer `zOrder` (`addLayer( name, fontName, offsetPx, zOrder )`). Layers are sorted ascending before dispatch so rendering order is deterministic regardless of registration order, like the zoning of RF bands:
  * **`zOrder = 0..49`:** User application text, labels, and HUD layers (drawn first, underneath system overlays).
  * **`zOrder = 50..99`:** Win98 tool window text layers (drawn above user content, below system toasts and console).
  * **`zOrder = 100..199`:** Floating toast notifications and startup splash (`toastBg`..`toastHi`).
  * **`zOrder = 200+`:** Drop-down developer console and Walrus inspector (`termBg`..`termHi`, always topmost).
* **Scaling & Offsets:** Each text layer supports integer scaling (`layer.scale = 2`) and pixel offsets (`layer.offsetPx`), using a Code Page 437 font atlas, or one of two others that might make more sense in special cases.
* **YAML & Struct Driven Window Instantiation:** Load windows via `gui.loadYaml( path )` or `gui.addWindow( cfg )` without any immediate-mode UI boilerplate code.
* **Basic Library of Widgets & Tabs:** Demo window shows some basic features of the UI setup like 2-row beveled tab bars, labels, buttons, sprite navigation buttons (`back`, `forward`, `home`, `up`, `refresh`), checkboxes, radio groups, float/int sliders, text inputs, dropdown lists, progress bars, and separators.
* **GPU Picking+UI Bindings:** Renders beveled quads with a 2-channel picking encoding (`pickId` in bits `[0..15]`, linear gradient parameter in bits `[16..31]`) for smooth slider dragging and future picking-inspector thumbnails. Bind actions to buttons with `gui.bindButton( win, id, lambda )` and read/write state of the variable associated with a control via `gui.getFloat` / `gui.setFloat` / `gui.getInt` / `gui.getString`. The variable for a given window lives with the window over the lifetime of the window - you use these accessor functions for direct access. This is a design choice for simpler overall handling.

### Simple 3D Drawing Primitives & TinyBVH Integration For Raytracing (`src/`)
* **Primitive Renderers:**
  * `sphereRenderer_t`: Depth-correct point sprite analytic spheres also used to draw 16x16 folder sprites in the walrus viewer. Supports limited alpha with dithered transparency, using a Bayer pattern.
  * `capsuleRenderer_t`: Ray-cast analytic capsules and tapered capped cones (`iRoundCone`), using the same scheme for dithered transparency.
  * `lineRenderer_t`: Depth-shaded, for simple drawing using Vulkan API lines.
* **GPU Acceleration Structure (`bvhSystem.h` ? `bvhAccel_t`):** Builds SAH BVHs on the CPU via `tinybvh` and double-buffers `bvhGpuNode_t` and `bvhPrimitive_t` (spheres, spherical caps, capsules, capped cones, and alpha-masked bindless textured quads included as custom leaf primitives) to GPU SSBOs.

### "Walrus" Prototype Codebase Navigator (`src/hyperbolicGraph.h` + `walrusView_t`)
* Visualizes directory hierarchies (defaulting to a view of Violet's own codebase) in 3D hyperbolic space, in the style of CAIDA's Walrus graph visualization tool. It's also setup to visualize other hierarchies, with node sizes based on filesize, but this is not as well tested. In the engine code view setup, the selected node will show folder information on a folder, or the contents of a selected text file.

### Integrated Developer Console & Configuration (`src/terminal.h` + `violet.yaml`)
* **CVars & Commands:** Register typed console variables (`BOOL`, `INT`, `FLOAT`, `IVEC3`, `VEC3`, `STRING` - can be set by the user, they are mostly used to control runtime behavior) and commands with `Tab` autocomplete, serialization to a `violet.yaml` config file (`saveConfig` / `loadConfig`), and snapshots of the codebase for efficient ("machine-readable") serialization of all code in the engine (`sourcedump [all]`).
