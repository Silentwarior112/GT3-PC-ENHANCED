# Open Tourist 3 standalone port roadmap

The project ships a standalone Vulkan game. The Windows game and its Direct3D renderer have been retired. Linux x64 is the working reference. The first native ARM64 target is a MacBook with M4 Pro running macOS. The Retroid Pocket Nova follows as the second ARM64 target.

| Order | Standalone target | Status | Acceptance on the target |
| --- | --- | --- | --- |
| 1 | Linux x64 | Playable and verified in Arcade on US v1.10 | Finish a multi-lap event, save, return to the menus and start another race. Measure physical steering-to-display latency and sustained frame pacing. [Arcade latency results](x64_port.md#controller-latency) |
| 2 | MacBook with M4 Pro | Planned, first ARM64 target | Launch a native arm64 macOS executable. Mount the same disc, navigate the menus, drive a race with sound and play the wet Route 5 replay through its camera cuts. Reopen a save after relaunch. |
| 3 | Retroid Pocket Nova | Planned, after the MacBook | Install and run a native ARM64 build on the handheld. Repeat the race and replay with built-in controls, verify suspend/resume and save persistence, and measure sustained frame times and audio underruns. |

## Current baseline

- The full Linux x64 and i686 games share the game code and direct Vulkan renderer. The i686 build supplies side-by-side regression captures. The standalone launcher starts `gt3pc_vk`.
- Linux x64 uses SDL3 for native Wayland desktop windows, direct KMS/DRM console output, controllers and audio, FreeType fonts, FFmpeg media, ISO/CHD access and XDG settings and saves.
- The US v1.10 disc boots on x64. Arcade accepts driving input. Models, textures, sound, movies, wet reflections and replay camera cuts have comparisons against i686. The tracker gives the exact scope of each result. [Native x64 port tracker](x64_port.md)
- GPU fixtures exercise GS primitives, VIF/VU1 models, depth, alpha tests, blending, framebuffer copies, palette effects, FXAA and readbacks. Performance snapshots feed the Open Tourist 3 Grafana dashboard.

## Linux Vulkan and x64 follow-up

- Repeat the fixed 60 Hz and adaptive 120 Hz checks on a second display.
  The RX 9070 XT now selects both modes correctly on HDMI. Profile the
  crowded six-car grid at 4K120 and remeasure controller latency at fixed 60 Hz.
  [KMS measurements](x64_port.md#controller-latency)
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
- Use PCSX2's software renderer and the original disc as the reference for new
  visual checks. Both forward S-5 camera cuts match the retail interval and
  vertical framing. Compare tracking between cuts and wet-road brightness. Capture reverse
  Route 5 Wet and the S-8 wheels and meters. The PAL sample confirmed
  50 Hz retail output and roughly 60 native simulation ticks per second.
  Compare matched PAL race and replay timing next.
  [PCSX2 comparison](x64_port.md#retail-software-renderer-comparison)
- Complete output scaling details, anti-aliasing, anisotropic filtering and
  screenshot geometry. Low-resolution source art and movies retain their
  source detail; rendering geometry at a larger size cannot recreate it.
- Verify USB controllers present at startup and hotplug/reconnect, two-player
  mapping, rumble, keyboards and wheels. Avoid restarting a user's session
  unnecessarily while collecting measurements.
- Add GPU timestamp timings and audio underrun counters to the dashboard.
  Current renderer timings measure CPU wall time, including synchronous waits.
- Exercise the installed Vulkan game and launcher on a second Linux installation.
  Verify bundled libraries and shaders, disc selection and controller input.


The x64 build keeps the original four-byte addresses in disc records. Decoded host pointers use the native width. Continue checking relocation, serialization and arithmetic against the existing fixtures as more game modes are exercised.

## First ARM64 port on the M4 Pro MacBook

- Build the asset and arithmetic fixtures with an arm64 macOS toolchain. Exercise saved EE addresses and moved packets there. The Linux x64 executable relies on a low-address arena, compact pointer fields and a non-PIE image. Check each assumption on macOS and use explicit offsets where a native address cannot fit a game word.
- Replace x86-specific timing, floating-point controls and SIMD where the ARM64 build reaches them. Compare model transforms, VU arithmetic, sound samples and fixed-tick replay state with the Linux x64 captures.
- Bring up window presentation, input, audio and user data paths on macOS. Exercise the graphics features the game actually uses, including VU1 model shaders, blending and framebuffer readbacks, through Vulkan on the shipping backend.
- On the M4 Pro, record the disc revision, output resolution and frame times for a menu, a six-car race and the wet replay. Compare the road reflections and the frames on each side of a camera cut.

## Second ARM64 port on the Retroid Pocket Nova

Reuse the ARM64 engine and comparison fixtures from the MacBook. Verify the handheld's installed operating system and graphics capabilities when bringing up its standalone package. Test built-in analog controls and audio, reopening the game after suspend, and loading a saved race or replay. Record frame times, memory use and audio underruns over a sustained race at the tested resolution.
