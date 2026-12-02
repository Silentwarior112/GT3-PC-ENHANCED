# Gran Turismo 3 Linux roadmap

The delivery target is a **libretro core with a direct Vulkan renderer**.
The standalone Linux executable is the current bring-up and debugging host.
Linux display output remains KMS/DRM only. ARM64 via FEX is an intermediate
compatibility route. Native x64 component work is underway. Native ARM64 is a later milestone.

## Current baseline

- Native Linux **32-bit x86** game and platform build; no Wine/Proton runtime.
- SDL3 KMS/DRM display, controllers and audio; FreeType fonts, FFmpeg media,
  native ISO/CHD access and XDG configuration/save paths.
- `gt3pc_vk` runs the actual game through direct **Vulkan 1.4**, without DXVK
  runtime linkage. The older `gt3pc` target remains available for comparison.
- GS primitives/GIF, VIF/VU1 models, depth, alpha tests, blending, framebuffer
  copies, palette effects, flare queries, FXAA and readbacks have GPU fixtures.
- Output-relative internal resolution, filtered presentation, larger font
  rasterization and persistent content-keyed decoded texture caching added.
- Opt-in performance snapshots and a dedicated **Gran Turismo 3** Grafana
  dashboard, scraped by the machine's existing Prometheus instance.
- The game still depends on original 32-bit pointer/data layouts and x86
  floating-point/SIMD behavior. Native x64 renderer, asset and scheduler checks
  run independently. Full-game x64, native ARM64, FEX and libretro remain open.

## Milestones and acceptance criteria

| Order | Milestone | Status | Completion criteria |
| --- | --- | --- | --- |
| 1 | Stable native Vulkan Linux baseline | In progress | Menu, car selection, race and replay checked on real data; sustained frame pacing, correct image and controller hotplug; bounded caches; no renderer exceptions or validation errors in the exercised paths. |
| 2 | Reusable engine and host interfaces | Planned | Frame stepping, input, audio, paths, time and graphics ownership separated from the standalone process; start/stop/reload works without exiting the host. |
| 3 | x86 libretro core | Required | `gt3_libretro.so` loads real content in a matching x86 frontend, renders through libretro Vulkan, produces audio and accepts controllers; clean unload/reload and save persistence. |
| 4 | ARM64 Linux using FEX | Compatibility milestone | The x86 core and a matching x86 frontend run through FEX on real ARM64 hardware; native Vulkan forwarding, KMS output, input and audio verified and benchmarked. |
| 5 | Native x64 | Component work in progress | File/guest addresses separated from host pointers, fixed disk layouts retained, x64 standalone and libretro builds pass the same game scenarios. |
| 6 | Native ARM64 | Later | Portable arithmetic, SIMD, alignment, atomics and timing backends validated; ARM64 standalone and libretro builds run without FEX. |

No dates or ARM performance claims are assigned until the preceding milestones
have a measured baseline and the target hardware is available.

## 1. Finish the Vulkan baseline and measure it

- Verify the texture cache improvement in the same car selection scene that
  previously ran at roughly 8 FPS. Compare frame intervals and cache misses
  after warm-up, at the same internal resolution and validation setting.
- Complete reference checks for the reported zoom/cropping. The extra
  field-coordinate scaling is corrected and has a regression test.
- **Fixed and confirmed in the stationary steering scene:** tires appearing
  through/away from the car. Full-size depth now survives smaller effect
  targets at the same GS address. GPU readback tests cover this transition;
  the user confirmed correct tire rendering after the restart.
- Exercise framebuffer reuse and RGB/high-byte ownership during race startup;
  cover aliases, depth sampling and effects with focused pixel checks.
- Compare menus, car previews, race and replay against reference captures.
  Check NTSC and PAL timing independently; higher rendering FPS must preserve
  each version's simulation speed.
- Complete output scaling details, anti-aliasing, anisotropic filtering and
  screenshot geometry. Low-resolution source art and movies retain their
  source detail; rendering geometry at a larger size cannot recreate it.
- Verify USB controllers present at startup and hotplug/reconnect, two-player
  mapping, rumble, keyboards and wheels. Avoid restarting a user's session
  unnecessarily while collecting measurements.
- Add GPU timestamp timings and audio underrun counters to the dashboard.
  Current renderer timings measure CPU wall time, including synchronous waits.
- Make the native Vulkan target the packaged default once this baseline is
  verified; update installation of SPIR-V and remove residual legacy-only
  build dependencies from the native path.

## 2–3. Make libretro the supported integration

Use a common engine/renderer with two host adapters: standalone SDL/KMS and
libretro. A core must not create its own SDL window, acquire DRM master or own
a swapchain. For Linux, the frontend supplies the KMS presentation path.

Work required before a functional core:

- Replace process-lifetime initialization, fatal exits and the current `_Exit`
  cleanup workaround with explicit initialization, stop, worker joining and
  state destruction. Audit global state for repeated content loads.
- Introduce a deterministic frame boundary so `retro_run` advances the game
  by one frontend tick. Preserve the game's region-specific clock and audio
  scheduling. Marshal frontend callbacks onto their required thread.
- Negotiate the Vulkan device/features and use the frontend's rendering
  interface: shared device and queue, returned image, semaphores, sync indices
  and queue locking. Keep the GS/VU1 executor independent of presentation.
  Vulkan 1.4 and current shader feature requirements need explicit checks and
  a useful load error when the frontend/device cannot supply them.
- Route controller polling, analog axes and rumble through libretro callbacks.
  Route PCM audio through the batch callback with bounded buffering.
- Use frontend content/system/save directories and VFS where appropriate;
  expose core options for graphics, region/timing and existing enhancements.
  Load user-supplied ISO/CHD or supported extracted data without bundling assets.
- Implement the core API, metadata and build target, then verify load, run,
  pause, reset, unload, second load, resolution changes and context teardown.
  Keep memory-card saves persistent across these operations.
- Report save states as unsupported until engine, scheduler, audio and GPU
  state can all be serialized and restored correctly. An API-shaped stub is
  not a completed core.

The [libretro core development documentation](https://docs.libretro.com/development/cores/developing-cores/)
and [canonical Vulkan interface](https://raw.githubusercontent.com/libretro/libretro-common/master/include/libretro_vulkan.h)
define the integration contract; the lifecycle refactoring above comes from
the current standalone implementation.

## 4. ARM64 compatibility through FEX

[FEX](https://github.com/FEX-Emu/FEX) can run x86/x86-64 Linux binaries on ARM64
and forward supported library calls such as Vulkan to host libraries. This is
a candidate route, not an ARM build or a verified KMS configuration for GT3.

- First prove the standalone x86 Linux executable on an ARM64 machine with a
  suitable guest root filesystem and Vulkan driver; test 32-bit Vulkan
  forwarding and this renderer's required features explicitly.
- For libretro, run a **matching x86 frontend and x86 core under FEX**. A
  native ARM64 frontend cannot directly load the current x86 shared library.
  A native frontend plus an emulated worker would require a separate IPC,
  graphics-sharing and audio/input bridge; that is additional architecture.
- Validate KMS/DRM, controller reconnect, audio, storage, frame pacing and
  memory on the actual ARM64 system. Separate translation overhead from
  rendering cost with the same telemetry and repeatable scenes.
- Record FEX/rootfs/driver versions and guest/host architectures alongside
  benchmark results. Do not promise 60 FPS before those measurements exist.

## 5. Native x64: preserve data formats, change host representation

The [x64 port tracker](x64_port.md) records subsystem status, build commands and
cross-architecture comparisons.

Changing the CMake pointer-size guard is insufficient. Models, texture sets,
menus and other assets carry 32-bit addresses that are currently relocated
into in-place pointer fields.

- Inventory pointer/integer casts, packed runtime structures, relocation code
  and serialization. Distinguish fixed disk/guest layouts from host objects.
- Introduce checked 32-bit offsets/handles and explicit resolution to host
  pointers, or decode assets into separate host-side objects. Preserve disk
  formats, original field offsets and save compatibility.
- Move API-neutral services and tools first: texture/layout decoding, asset
  inspection, metrics/exporter, filesystem/media adapters and renderer pieces.
  Existing independently built 64-bit tools are useful checks, not evidence
  that the whole game is 64-bit ready.
- Remove the global 32-bit restriction only after dependent components are
  isolated. Build both architectures and compare loading, arithmetic and
  captures using the same content. Test memory beyond the 32-bit address range.

## 6. Native ARM64: remove x86 execution assumptions

- Reuse the host-pointer/data-format separation from the x64 milestone.
- Replace or isolate SSE intrinsics, x87 control, `rdtsc`, x86 assembly and
  architecture-specific compiler flags. Keep a portable reference path;
  introduce NEON only with arithmetic equivalence checks.
- Audit alignment, unaligned accesses, strict aliasing, integer overflow and
  atomics. Preserve EE/VU floating-point behavior and disabled FP contraction.
- Cross-compile and run real tests on ARM64. Compare model transforms,
  lighting, simulation timing, media, input, saves and rendered captures with
  x86/x64. Continue measuring long races and repeated content loads.

The final artifacts are native x64 and ARM64 libretro cores plus the small
standalone debugging host. FEX remains an optional compatibility route.
