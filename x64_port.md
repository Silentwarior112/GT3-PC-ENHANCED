# Open Tourist 3 native x64 port tracker

The `linux-x64-game` preset builds the full Linux Vulkan game as an x86-64 process. The US v1.10 disc boots, the Arcade menus accept keyboard input, and a six-car race runs with player input and native rendering. The `linux` preset selects the same x86-64 game. The i686 results below record earlier porting checks. The `linux-x64` preset provides asset tools and component tests. The standalone ARM64 targets are the M4 Pro MacBook first and the Retroid Pocket Nova second. [Project roadmap](ROADMAP.md)

## Standalone x64 game

Build the native Linux executable with Clang and run it from a Wayland desktop or KMS/DRM console.

```sh
cmake --preset linux-x64-game
cmake --build --preset linux-x64-game
ctest --test-dir build/linux-x64-game --output-on-failure
build/linux-x64-game/bin/gt3pc_vk --data /path/to/installed-game --new-game
```

The standalone executable links the game, Linux scheduler, media libraries and Vulkan renderer. Ordinary host pointers are eight bytes. Relocated fields in the disc records occupy four bytes. Game arenas, game-thread stacks and built-in packets are allocated at addresses representable by the original EE address words. The Linux build uses Clang’s compact pointer types and a non-PIE executable for this purpose.

## Subsystem status

“Verified” applies to the operation in the evidence column. “Partial” means an x64 implementation runs but still has an open game-facing dependency. “Open” means this tracker has no x64 acceptance result for that subsystem.

| Subsystem | Status | Current evidence | Next acceptance check |
| --- | --- | --- | --- |
| Linux build and dependencies | Verified for standalone Vulkan | LP64 Clang links the full game with native Vulkan, SDL3, libchdr, SQLite and FFmpeg. The installed x64 package boots the US disc through the launcher. The game build passes 14 tests and the component build passes nine. | Repeat on a second Linux installation. |
| Native Wayland presentation | Verified on headless Sway with RADV on the RX 9070 XT | The renderer passed GS and overlay pixel readback at 60 Hz. The PAL Mid-Field replay completed with FSR 4.1.2 Quality on a 120 Hz output. Screenshots followed a window resize from 960×640 to 800×513, Alt+Enter to 1600×1000 fullscreen and back, then 2× desktop scaling to 1600×1026. Vulkan validation recorded zero errors and warnings. | Measure physical desktop latency and frame pacing alongside direct KMS on the same monitor. |
| File addresses and fixed layouts | Verified for the sampled US v1.10 and PAL v1.00 layouts | The i686 and x64 loaders matched on 260 US and 262 PAL files at each of two addresses, including every byte of both realtime-language files. | Exercise additional GCF section contents. |
| VIF model inspection | Verified for sampled US and PAL formats | The PAL car, wheel, UK course, course preview, pylon and flare exports matched the original i686 exporter. | Extend the runtime-generated model packet comparisons. |
| Game model loading and drawing | Verified for sampled US and PAL cars and Arcade | Each disc produced 45 byte-identical paired car captures. The US set includes visible animation and the PAL set includes a PAL-exclusive body. Six US cars also passed the separate body and axle comparison. | Verify a visibly animated PAL car in a race. |
| Wet-road reflections and replay camera cuts | Verified on US in both directions against i686 and at both forward cuts against PCSX2 software. PAL verified against i686 through the first forward cut. | The first two US S-5 cuts are 361 fields apart and have zero measured vertical offset at 640×448. The PAL-specific replay matched at 12 buffer checkpoints spanning its first cut. | Capture the PAL S-5 director sequence on PCSX2. Compare tracking and reflection intensity between cuts and capture the reverse course. |
| Generated tire, brake and meter packets | Verified for the US v1.10 and PAL v1.00 S-8 replays on RADV | On each disc four wheels produced 44 matching packets. Brake clearance, shadows, glow, tread and wheel-face blur, all four detail levels and the instrument scales matched i686. | Repeat on a second GPU and with an aftermarket wheel fitted in the garage. Compare PAL wheel motion with retail. |
| Textures, palettes and fonts | Verified on US v1.10 and PAL v1.00 on RADV | Each disc passed all 2,858 named images, 7,318 kanji cells and the 21 framebuffer pairs for bitmap fonts, replacement fonts and animated course palettes. | Repeat on a second GPU. |
| Vulkan rendering and KMS presentation | Verified in an Arcade race | Live 3840×2160 KMS captures show the track, rival cars, rear-view mirror, minimap, rank and instruments on RADV. | Check split-screen race presentation and another GPU. The wet replay comparison is recorded below. |
| EE scheduling | Verified through race startup and driving | Loader, pad, audio, render and physics workers ran together. The Linux scheduler suite passes with the x64 game stack allocator. | Repeat race changes and exercise memory pressure. |
| Heap, startup and runtime ABI | Verified on the tested route | A 768 MiB low-address arena, guarded game-thread stacks, fixed-size disc records and native callback arguments support a playable race. | Audit remaining pointer casts in less-used game modes and save paths. |
| Disc, volume and databases | Verified for US ISO and PAL ISO, DVD CHD and converted installation | The PAL ISO and CHD each exposed 5,428 files in 57 folders and 80 courses. All five PAL languages selected the European databases. The extracted PAL installation reached Arcade using its SQLite databases. | Check another release when available. |
| Menus and input | Verified for Arcade selection, driving and DualSense detection at startup | Keyboard Start skipped the intro and repeated accelerator input moved the car from the grid. With a physical DualSense paired to a Pico 2 W running DS5Dongle v0.8.0, the installed PAL game assigned the PS5 Controller to port 1 at startup. | Drive and feel rumble with the DualSense, reconnect it mid-race, and check two-player assignment and wheel force feedback. Exercise GT Mode and return from a finished event. |
| Controller latency | Verified lower than PCSX2 in the tested 1080p120 Arcade configuration | A virtual gamepad drove the menu highlight and live tachometer in standalone x64 and retail PCSX2. All 48 accelerator presses and 48 releases reached the first native gamepad read after the sampling change. [Results and settings](#controller-latency) | Measure a physical steering input through panel scanout and repeat on another GPU. |
| Simulation and race state | Verified in a six-car race | The local player (input ID 256) accelerated from rest past 30 m/s, crossed the start line and moved from sixth to fifth. | Compare fixed-tick trajectories with i686 and complete a multi-lap event. |
| Sound and movies | Verified for US and PAL disc sound and PSS decoding on Linux | Both discs matched across architectures for engine, sequencer, streamed race music, opening PCM and movie timing. The PAL opening and looping menu movie advanced at 25 fps. | Measure physical A/V latency on another output device. |
| Saves and replays | Verified for x64-written Arcade replay playback on i686 and x64 | Both games loaded the same four-car recording from the native x64 replay serializer. The stock S-5 and Grand Valley recordings also play on x64. | Save and load through the memory-card UI. Reopen an i686-created replay on x64 and round-trip a career save. |
| Standalone game | Verified in Arcade | The full ELF64 Vulkan game opens the mounted disc, accepts input, drives and exits normally after bounded runs. | Complete an event, relaunch and reopen the saved game. |

## Disc relocation inventory

The production loaders rewrite 32-bit EE address words in game-owned memory. The comparison tool gives both executables the same two ELF load ranges, at `0x18000000` and `0x38000000`, and fingerprints every byte after each fresh load. The bounded inspection tools separately test host buffers above 4 GiB. [Disc comparison runner](tools/verify_x64_disc.py) · [Loader entry points](tools/linux_host/disc_layout_driver.cpp) · [High-address and bounds tests](tools/vulkan/asset_view_test.cpp)

| File family | Production readers and representation | Coverage |
| --- | --- | --- |
| Cars, tires, wheels and brakes | T446, T447, T449, T455 and T456 resolve independently based child records. GTM1, animation, sprites, VIF and Tex1 have nested packet and texture tables. | Day and night AM0006 through the game loader. Earlier bounded GTCI, GTBR, tire, wheel and VIF comparisons are recorded below. |
| Courses | T179 dispatches to camera and replay paths, minimap, flares, vision, GTM1, sprites, runway, enemy lines and course sound. Child formats use their own bases. | Complete relocated images of US Route 5 Dry and Tahiti Maze, including the child tables present in each file. |
| Trophy models and data-logger maps | T459 reads a 0x40-byte prize header. T088 reads a 0x34-byte logger header followed by Tex1. Both headers now keep their saved addresses in four-byte fields. | All 98 PRZ0/PRM0 files and 81 LGM0 maps. Synthetic files independently check null references, adjacent scalar bytes, a saved base of 0x81000000 and a second relocation at the same address. |
| Menu layouts and links | T243 relocates PMB pages, items and textures. T241/T242 load MBL pages and nested buttons. Compact MBL strings occupy 32 bytes and current strings occupy 64. | Two Arcade PMB archives and all 51 MBL files. The latter include 32 current files, 15 with 0x8c-byte page headers and four with 0x6c-byte headers. Both compact forms expand before relocation. AddressSanitizer and UndefinedBehaviorSanitizer also passed all 51 files and truncated inputs. |
| Fonts, images and text | PGL relocates bitmap font faces, Kanji glyphs and Tex1 transfer/CLUT tables. T506 resolves image-pack entries. T517 resolves names and language tables in realtime text. | Both FT01 fonts, the KNJI font and nested Tex1 records. All 14 current-layout image packs matched at two load addresses. T517 found every indexed name and both architectures matched an independently relocated whole file for all seven language blocks on both discs. |
| Game configuration | T436 relocates GCF section references. T435 dispatches section contents to T437–T445. | The section table and target addresses match for all three GCF files. Section contents have separate readers and were outside this comparison. |
| Sound banks and metadata | T463, T466, T467 and T469 relocate MSEQ, MADS and GTSE tables. The sound driver relocates INST programs and zones, ENGN segments and SEQG tracks. SPU RAM addresses use the sound processor’s units. | All three metadata files compared in full. Instrument, engine and sequence banks also passed the PCM comparison. |
| Saves, replays and memory-card icons | T077 reads icon words and animation records. Save and replay serializers have separate versioning and runtime state. | See the save and replay tracker row for interchange testing. |

## Next game checks

1. Compare tracking between the forward S-5 cuts and isolate the wet-road reflection contribution against PCSX2 software. Follow with reverse Route 5 Wet and an S-8 retail capture for brake glow, wheel blur and the instrument scales.
2. Complete an event, return to the menus and enter another race in the same process. Check memory-card saves and reopen an existing replay on x64.
3. Compare the PAL replay clock and race framing with the 50 Hz retail output. Repeat the standalone tests with a physical controller and a second GPU.

## Controller latency

The Linux Vulkan render loop now executes the current game draw list and presents its buffer. Previously it showed the previous buffer and then executed the new list. At the normal tick rate the game now submits the picture before waiting for the next input sample. Interpolated frames still apply their frame cap before presentation. Game ticks drive simulation and controller reads. [Render loop](src/game/app/T002_render_thread.cpp)

On 2026-12-02 the US v1.10 disc ran on a Ryzen 7 9800X3D and Radeon RX 9070 XT with RADV 26.3.1. The matched 1080p comparison uses the same HDMI output, 120 Hz physical video timing and enabled variable refresh. Standalone uses direct KMS, 100% render scale and a static NTSC simulation clock. PCSX2 2.8.2 uses 100% emulation speed, 1× internal resolution, original 4:3 and automatic deinterlacing. Gamescope directly scans out the emulator’s 1440×1080 image on the 1920×1080 output. Both emulator renderers use Vulkan presentation and optimal frame pacing (`VsyncQueueSize=0`). [PCSX2 GS options](https://github.com/PCSX2/pcsx2/blob/v2.8.2/pcsx2/Pcsx2Config.cpp#L921-L934)

The menu test alternates between Single Race and Time Trial. The race test measures accelerator input until the tachometer needle moves in the six-car Super Speedway Arcade race, with the brake held at idle. Each cell gives median / p95 in milliseconds over 32 menu presses or 24 accelerator presses. The endpoint is the first observed response in the Linux KMS primary framebuffer. Physical controller transport and panel delay are outside the measurement. [Benchmark and reproduction](tools/latency/README.md)

| Build | Arcade menu (ms) | Accelerator to tachometer (ms) |
| --- | ---: | ---: |
| Standalone before | 56.0 / 64.4 | 67.6 / 85.0 |
| Standalone updated | 33.0 / 38.3 | 69.4 / 84.5 |
| Standalone, Low Latency Driving | — | 59.9 / 69.1 |
| Standalone, Low Latency Driving with updated input sampling | — | 52.3 / 65.4 |
| PCSX2 software | 94.2 / 100.6 | 91.5 / 99.7 |
| PCSX2 Vulkan | 91.8 / 100.5 | 91.2 / 100.0 |

All configurations used application VSync. Standalone used a three-image FIFO swapchain and PCSX2 used mailbox presentation. The before build was `fefbc6c`. A separate two-image experiment worsened the native race p95 to 100 ms. [Per-press measurements](tools/latency/results/2026-12-02-1080p120.csv)

**Low Latency Driving** is available under **F2 → Display** or as `LowLatencyDriving=on` in the `[Graphics]` section of `gt3pc.ini`. It draws live races on game ticks, giving up intermediate frames on high-refresh displays. With the default off, the render-loop change cut menu latency by 23 ms and the driving medians were within 2 ms of each other. Enabling the option reduced driving latency by a further 9.6 ms at the median and 15.3 ms at p95. An S-5 replay with Low Latency Driving enabled still entered its 90 Hz capped interpolation path.

**Fixed-refresh KMS output.** Before the fix, the bundled SDL chose the first Vulkan mode with matching dimensions. A request for 1080p60 selected 120 Hz on the RX 9070 XT. A diagnostic build that selected 60 Hz with VRR still enabled presented about 30 fps. At 640×480 the vblank counter sometimes fell to 14 Hz. The production driver now selects the closest Vulkan refresh at the requested extent, uses fixed timing through 61 Hz and enables adaptive sync on capable high-refresh outputs. It restores a changed VRR property on normal exit. The game logs the selected Vulkan timing and uses it for frame pacing. [KMS driver changes](cmake/patches/sdl3-kms-refresh.patch)

On HDMI-A-2, a PAL menu run with VSync on and a static simulation clock measured the following over seven seconds after startup. The physical mode came from the active DRM CRTC, the vblank rate from its sequence counter, and the presented frame rate from the game's frame counter.

| Build / request | Physical mode | VRR | Vblanks/s | Presented fps |
| --- | --- | ---: | ---: | ---: |
| Previous, 1080p60 | 1920×1080 at 120 Hz | On | 59.92 | 59.94 |
| Fixed, 1080p60 | 1920×1080 at 60 Hz | Off | 60.00 | 59.92 |
| Fixed, 640×480 at 60 Hz | 640×480 at 60 Hz | Off | 60.00 | 59.94 |
| Fixed, 1080p120 | 1920×1080 at 120 Hz | On | 59.93 | 59.93 |

The **F2 → Display → Output Refresh Rate** setting also worked with the resolution left at the display default. On the same HDMI output, changing the setting from 100 to 120 Hz and relaunching changed the measured CRTC mode from 3840×2160 at 100 Hz to 3840×2160 at 120 Hz. Fixed-rate and adaptive runs restored incoming VRR values of one and zero respectively. Repeat on a second output and remeasure fixed-60 input latency against PCSX2.

With Low Latency Driving off and the render cap at 120, the six-car PAL Arcade race presented up to 120 fps at 1080p. Three-second samples fell into the 60s with the field on screen. At 4K and 100% render scale, the crowded opening reached approximately 50 fps with full reflections. The simulation stayed near 60 updates per second. These race samples used the same automated Arcade route and start-grid input and are specific to the tested machine.

### Where the accelerator time goes

A diagnostic x64 build timed 24 presses in the same 1080p120 Super Speedway race with Low Latency Driving on. It drew an 8×8 marker into the completed race image immediately before submission. One color channel encoded the Cross button value returned by the gamepad read and another encoded the frame number. The observer read the marker and tachometer together from the same KMS framebuffer. The measured vblank rate during these trials was 59.95 Hz. [Per-press stage timestamps and frame numbers](tools/latency/results/2026-12-02-accelerator-stages.csv)

| Time from virtual accelerator press | Median | p95 |
| --- | ---: | ---: |
| Car physics accepted throttle | 11.7 ms | 19.1 ms |
| Direct button marker observed | 28.1 ms | 35.3 ms |
| 10% of red pixels left the idle needle region | 45.0 ms | 52.2 ms |
| 50% left the region (original benchmark) | 61.9 ms | 69.4 ms |

On every press, the 50% needle threshold appeared two displayed game frames after the direct button marker. On the first responding tick, the engine went from about 799 to 903 RPM and the spring-damped instrument reached about 828 RPM. The marker isolates the common input and rendering path. Steering filters, tire response, controller transport and the physical panel have separate timing. [Display RPM spring](src/game/car/physics/T296_car_drivetrain.cpp) · [Race HUD update](src/game/race/display/T154_race_display.cpp)

In six of the 24 trials, the first gamepad read after injection still returned a released button. Once the game read it as pressed, physics applied throttle a median 0.025 ms later. The median interval from that read to Vulkan submission was 15.7 ms. The observation followed submission by 0.6 ms at the median. This endpoint can precede physical scanout. An earlier 24-press run without the marker also saw nine presses miss the first read. These runs used the periodic controller cache in `b1f9ba2`.

### Sampling the controller at the game tick

Linux now refreshes SDL joysticks when the game takes a new controller reading. The worker still samples between ticks to catch short taps. It records a tap when a button goes down. Previously it recorded every sample of a held button, which could carry a released accelerator into the next tick. The game reads the current axes for pads, wheels and named devices on the same tick. The headless regression also checks that a tap which finishes between reads reaches exactly one game tick. [Controller sampling](src/platform/gamepad.cpp) · [Regression test](tools/linux_host/controller_tick.cpp)

Two diagnostic runs on the same six-car Super Speedway race compared `b1f9ba2` and the updated x64 build. Both used 1080p120 with VRR, Low Latency Driving enabled and a measured 59.94 Hz vblank rate. Each run injected 48 accelerator presses and 48 releases, with a randomized delay of up to one tick after reading the framebuffer. The first pad read missed 11 presses and all 48 releases on the old build. The new build caught all 96 changes on the first read. [Per-edge timestamps and frame numbers](tools/latency/results/2026-12-02-controller-edges.csv)

| Time from virtual controller change | Previous median / p95 | Updated median / p95 |
| --- | ---: | ---: |
| Press to physics applying throttle | 11.8 / 18.7 ms | 6.2 / 15.2 ms |
| Release to physics dropping throttle | 24.8 / 33.1 ms | 8.8 / 16.0 ms |
| Press to button marker in framebuffer | 26.0 / 35.4 ms | 19.6 / 28.6 ms |
| Release to button marker in framebuffer | 40.8 / 47.9 ms | 24.1 / 29.6 ms |
| Press to 50% tachometer threshold | 59.4 / 68.9 ms | 52.9 / 62.0 ms |

The tachometer threshold followed the marker by exactly two game frames on all 96 presses across the two builds. In the updated build the median responding pad read to frame submission took 12.9 ms. In a separate three-second CPU profile of the production race before the timing trials, GS texture writes accounted for 16.7% of sampled user-space cycles, texture cache key construction for 12.8% and GS block address calculation for 10.4%. These are candidates for reducing render time. A physical wheel-to-panel test remains open. [Texture upload](src/engine/pgl/native/gs_tex_space.cpp) · [Texture cache key](src/engine/pgl/vulkan/texture_key.cpp)

The production game also ran the original 24-press tachometer benchmark with the marker and timing probes removed. It measured 52.3 ms median and 65.4 ms p95 against the saved PCSX2 software reference of 91.5 ms and 99.7 ms on the same output mode. [Production and PCSX2 samples](tools/latency/results/2026-12-02-1080p120.csv)

### PAL replay speed and Vulkan FSR 4.1.2

The PAL Tahiti R-8 demonstration previously advanced only 321–396 game ticks per ten seconds. Recording a slow frame delayed the emulated vblank interrupts that paced normal replay playback. The replay now advances against the monotonic clock at the selected game tick rate. Under sustained load the renderer can show fewer pictures while the replay continues at its recorded speed. [Replay timing](src/game/app/pc_frame.cpp)

At 4K, GS draws that read destination color or alpha repeatedly copied the entire color attachment. Vulkan now copies the intersection of the pixels changed since the last snapshot and the pixels the next draw can read. It tracks alpha separately so RGB-only draws can reuse a valid alpha snapshot. Reads with unknown coverage keep the conservative bounds. This preserves destination blending, reflections, depth of field and particles. [Framebuffer snapshots](src/engine/pgl/vulkan/targets.cpp) · [GS draws](src/engine/pgl/vulkan/gs.cpp)

Measured on 2026-12-02 with the PAL disc, Tahiti R-8, RX 9070 XT, RADV 26.3.1 and 3840×2160 HDMI at 120 Hz. All runs used full road and car reflection detail, original replay depth of field, normal smoke opacity and a 120 FPS cap. The columns show consecutive ten-second windows starting at launch. The earlier build reached 19.8 FPS in its third window.

| Scene render mode | Input resolution | First window, FPS | Second window, FPS | Game ticks in the two windows |
| --- | --- | ---: | ---: | ---: |
| Earlier native build | 3840×2160 | 16.1 | 16.8 | 321 / 338 |
| Updated native build | 3840×2160 | 69.6 | 79.6 | 600 / 600 |
| FSR Quality | 2560×1440 | 74.4 | 82.1 | 600 / 600 |
| FSR Balanced | 2259×1271 | 76.3 | 84.1 | 601 / 600 |
| FSR Performance | 1920×1080 | 76.9 | 87.0 | 587 / 600 |

The Performance run logged 31 dropped catch-up ticks during startup. Every mode recorded zero dropped ticks in the second window. Sustained 120 FPS at full 4K output remains open.

The x64 Vulkan build offers AMD's 4.1.2 upscaler for a single race view under **F2 → Graphics → FSR 4.1.2**. It reconstructs motion from camera movement and scene depth, uses a reactive mask for changing pixels, and resets history at replay cuts. Cars currently lack independent motion vectors. The HUD is composed after upscaling. Linux loads AMD's signed Vulkan provider through the third-party ffx-vk-linux bridge. [Integration](src/engine/pgl/vulkan/fsr4.cpp) · [AMD SDK](https://gpuopen.com/manuals/fsr_sdk/techniques/super-resolution-ml/) · [Linux bridge](https://github.com/DuIslingr/ffx-vk-linux)

In the PAL S-5 wet replay, all 12 native before-reflection, after-reflection and scene buffers at ticks 47, 301, 302 and 303 matched the earlier build byte for byte. The director cuts at tick 302. At 1280×720, FSR Quality and native displayed frames differed by a mean 2.30–2.95 levels per 8-bit RGB channel at those four ticks. A separate full 4K FSR Quality rally run and the Vulkan command and effects fixtures reported zero validation errors or warnings. To repeat the displayed-frame check on an available KMS output, run `python3 tools/verify_x64_fsr4.py /path/to/pal-install /path/to/new-captures`. [PAL FSR regression](tools/verify_x64_fsr4.py)

#### FSR camera motion and depth — verified on the PAL S-5 replay

On the RX 9070 XT, the camera test held a view still for all 18 FSR Quality jitter phases, moved it sideways and upwards, then panned it. It read the actual GPU motion, depth and scene color, independently projected the disc's road collision triangles, and matched visible image features between frames. The two runs used 1280×720 HDMI with render scale set to 100% and 83%. A separate 3840×2160 run used the installed PAL configuration and full-detail reflections. AMD's input checker and Vulkan validation reported zero messages in the checked runs.

| FSR input size | Stationary motion across 18 phases | Road depth error, p95 | Road reprojection error, p95 | Visible feature error, median, move / pan |
| --- | ---: | ---: | ---: | ---: |
| 854×480 | 0 input pixels | 0.0009% | 0.0062 input pixels | 0.174 / 0.537 input pixels |
| 709×399 | 0 input pixels | 0.0006% | 0.0053 input pixels | 0.282 / 0.262 input pixels |

The road columns show the larger result of the two camera moves. Each used 140 independently projected points about 34–58 m away. The motion shader now accounts for the GS half-pixel raster offset and its depth viewport. FSR cleared history and emitted zero motion on free-camera entry, free-camera exit and the director cut at replay tick 302. The full-detail reflection test also uncovered a culled wheel face that skipped loading the brake-glow texture. Its glow pass now makes the texture resident when needed.

To repeat on an available KMS display, run `python3 tools/verify_x64_fsr_camera.py /path/to/pal-install /path/to/new-captures`. Run it again with a different output directory and `--scale 83` for the fractional-scale check. Set `GT3PC_FSR_DEBUG_VIEW=1` to display AMD's motion and history overlay during an interactive FSR replay. [Camera and depth regression](tools/verify_x64_fsr_camera.py) · [Motion shader](src/engine/pgl/vulkan/shaders/fsr_motion.comp)

#### FSR 4.1.2 work still open

| Item | Work | How to verify it |
| --- | --- | --- |
| 2 | Add object motion for visible car bodies, then independently rotating and steering wheels. Track the previous rendered pose per car and wheel, including between physics ticks. | Compare consecutive native and upscaled frames during a side-on pass, an overtake and a detail-level change. Look for trails along body outlines and spokes, and stale history when a car comes into view. |
| 3 | Compare FSR's own handling of changing pixels with the current color-difference mask. If a scene benefits from additional input, supply targeted coverage for rally dust, spray, lamps or wet-road reflections. The live mirror also needs motion appropriate to its own camera or separate compositing. | Run the same rally, wet and mirror shots with the current mask, with the mask omitted and with targeted coverage. Inspect several consecutive frames and measure the cost of the full-frame color history copy. |
| 4 | Evaluate the placement of replay depth of field and optional FXAA, both currently applied before FSR. Keep road reflections in the scene and the HUD and replay crossfade at output resolution. | Compare focus transitions and doubled or softened edges with full effects enabled. Time depth of field at output resolution before choosing its placement. |
| 5 | Evaluate texture detail at lower input resolutions. The Vulkan GS texture path samples level zero. AMD's suggested mip bias can only select finer detail where mip levels exist. | Compare road markings, fences and sponsor text in motion across all three presets. Limit filtering changes to texture paths that visibly benefit. |
| 6 | Extend the four-frame PAL Quality regression to uninterrupted sequences and measure GPU time per pass. | Inspect PAL and NTSC replay pans, cuts, dust and wet roads at 60 and 120 Hz output. Record median and p95 frame times for the whole frame and the motion, upscale and compositing passes on the RX 9070 XT. |

Other coverage includes separate history for split-screen players and a second supported Linux GPU/driver configuration. The working path already supplies jitter, reverse-Z depth, sRGB color, auto exposure and camera-cut resets. AMD treats reactive and transparency/composition masks as optional in 4.1.2. [AMD integration guide](https://gpuopen.com/manuals/fsr_sdk/techniques/super-resolution-ml/) · [Motion shader](src/engine/pgl/vulkan/shaders/fsr_motion.comp) · [Race pass order](src/game/race/core/T131_race_ps2_render.cpp) · [Current regression](tools/verify_x64_fsr4.py)

### PAL B-7 license countdown — verified on x64 Vulkan

The live B-7 Start sequence on the PAL disc (`L0B0007`) crossfades at countdown ticks 180, 120 and 60. The outgoing picture stored red and blue in the spare alpha bytes of the two alternating display buffers. Reusing those buffers erased each channel on successive frames while the separate green plane survived. At 4K on the RX 9070 XT the previous build showed this with FSR Quality. Its FSR-off control passed in the same configuration. The native fade now captures the outgoing picture once, before rendering the new view, and blends its RGB at output resolution using the game's cubic fade and original picture rectangle.

At 3840×2160 on 120 Hz HDMI, all three transitions and the first race frame passed with FSR off and with FSR 4.1.2 Quality (2560×1440 input). Each sample compares the composite with the expected blend of the outgoing shot and incoming scene. The largest mean red, green and blue errors on an eight-bit scale were 1.36, 1.42 and 1.28 with FSR off, and 1.34, 1.37 and 1.23 at Quality. The old Quality build reached 36.50 in red and 39.28 in blue. A separate two-draws-per-tick run checked both alternating display buffers at every sampled tick. The Vulkan effects fixture also verified that resizing and overwriting the source retains the saved colors and preserves destination alpha on x64 and i686.

Run `python3 tools/verify_x64_license_fade.py /path/to/installed-pal /path/to/new-capture-directory` on KMS with GDB, NumPy and the Vulkan validation layer. The test starts B-7 using isolated save and settings directories and keeps its raw captures. [B-7 countdown test](tools/verify_x64_license_fade.py)

### Track scenery visibility — verified on PAL Midfield and wet S-5

Midfield loads its scenery before the race. On the main straight, the original visibility grid added 22 parts in one replay tick as the camera crossed into the next section. A pole and a structure on the right appeared together. **F2 → Graphics → Levels of Detail → Always Best** now includes every part referenced by the course's main visibility grid for scenery and track lights. It preserves the local draw order. **Render Distance** still controls the far clipping plane. The PAL profile on the test machine uses 300%, giving Midfield a 3,000 m far plane.

| PAL replay | Visibility points | Groups selected at Normal, 100% | Groups selected at Always Best, 100% and 300% |
| --- | ---: | ---: | ---: |
| Midfield Time Trial (`AT010001_p`) | 30 | 87–234 | 592 at every point |
| Wet S-5 (`L0S0005_p`) | 42 | 18–109 | 274 at every point |

Driver-view Vulkan captures on Midfield at ticks 405 and 406 reproduced the original jump from 153 to 175 groups. At the same 100% render distance, Always Best showed the scenery before the boundary. The images of the right side of the straight agreed after crossing it. Before the texture transfer changes below, a 300-frame sample in the user's live six-car race took 23.9 ms median and 24.9 ms p95 at 3840×2160 with FSR Quality, Always Best and 300% distance on the RX 9070 XT.

Run `python3 tools/verify_x64_course_visibility.py /path/to/installed-pal /path/to/new-output` on an available game display. It checks both PAL courses at every visibility point, switches detail modes and distances mid-race, verifies local draw order and checks the parts submitted by the main draw. [Course visibility regression](tools/verify_x64_course_visibility.py)

#### High LOD performance on 4K HDMI

The six-car race repeatedly uploaded full-detail textures as aligned 32-bit rectangles, commonly 64×576 to 64×1024 pixels. The CPU calculated a GS address for each pixel. The native transfer now interleaves the two-pixel pairs from adjacent rows directly into each 8×8 block. It computes one block address per 64 pixels. The renderer also reads each 16-entry CSM1 palette bank from a single block. Short and unaligned transfers retain their individual pixel handling. [Texture uploads](src/engine/pgl/native/gs_tex_space.cpp) · [Palette loads](src/engine/pgl/native/gs_tex_decode.cpp)

On the RX 9070 XT, both builds used the PAL disc, Always Best, 300% render distance, full reflection settings and FSR 4.1.2 Quality at 2560×1440 input on a 3840×2160, 120 Hz display. Each run measured presented frames over the same 960 simulation ticks (360–1320) after race entry. The live case starts a six-car Arcade race on Midfield. The replay case plays the recording saved from the user's six-car race with a fixed camera seed.

| Midfield test | Average fps, before → after | Median frame time, before → after | p95 frame time, before → after |
| --- | ---: | ---: | ---: |
| Live Arcade race | 34.2 → 70.2 | 32.2 → 15.1 ms | 34.6 → 15.7 ms |
| Replay | 51.7 → 67.1 | 21.4 → 17.2 ms | 22.8 → 17.9 ms |

The block upload accounted for most of the frame-rate gain. Sustained 120 fps remains open. In eight driver-view captures with FSR off, the right side of the main straight matched the previous high-detail build byte for byte. Holding course animation at the same pose also gave identical full-frame RGBA captures immediately before and after the original visibility boundary. The texture tests compare whole blocks, written flags, wrapped addresses and both palette planes against individual GS accesses. [Transfer regression](tools/texdump/main.cpp) · [Palette regression](tools/vulkan/texture_key_test.cpp)

#### Replay frame times on 4K KMS

On 2026-12-04, the stock Seattle attract demo reproduced a sustained dip on the Ryzen 7 9800X3D and Radeon RX 9070 XT. Over ticks 995–1089 the v0.1.1 renderer averaged 39.6 fps. Vulkan call counts showed roughly 770 million pixels copied and 5,720 descriptor updates per presented frame in that shot. A GPU timestamp run placed most of the rendering time in the 3D scene. In the six-car Midfield recording, texture hashing accounted for about 10% of sampled CPU cycles. The game also waited for a CPU download of the flare visibility strip even though its flare models already sample the strip on the GPU.

The renderer now limits destination-color and destination-alpha copies to a conservative screen rectangle calculated from each eligible model batch. Draws crossing the camera plane, morphs, flares and uncertain bounds retain the full GS scissor for the copy. Vulkan image barriers use the stages that access each image. Draws can share descriptors while supplying their own uniform offsets, and overlapping textures reuse hashes of unchanged GS memory blocks. In the Seattle shot this reduced the copied area to 44 million pixels and descriptor updates to 633 per frame. Reading flare visibility directly on the GPU removed one fence wait per frame. Explicit readbacks, callbacks and the flare diagnostic still receive their CPU data. [Model feedback bounds](src/engine/pgl/vulkan/models.cpp) · [Vulkan barriers](src/platform/vulkan/context.cpp) · [Flare readback recording](src/engine/pgl/native/pgl_record.inc)

On Special Stage Route 5 Wet II, two camera cuts each triggered a burst of more than 200 texture cache misses. At least 201 textures in each burst had already been decoded and evicted. When the cache reaches its existing limit of 128 MiB or 2,048 entries, it now evicts older short-lived textures first. The camera cuts near ticks 1309 and 1780 stayed within the 16.67 ms frame budget in the instrumented run. [Texture eviction](src/engine/pgl/vulkan/gs.cpp)

On Grand Valley Speedway II, decoding 40 newly visible four-bit textures took 5.0 ms during the cut near tick 282. The indexed decoder now resolves a GS block once per row segment and expands each palette entry once per texture. In matched real-time runs, the worst frame around the cut fell from 20.41 to 14.50 ms. The Route 11 cut near tick 387 fell from 17.86 to 16.29 ms. The decoder regression compares every output texel against individual GS memory reads across partial blocks, wrapped and absent memory, padded rows, two palette formats, and raw indices. [Indexed texture decoder](src/engine/pgl/native/gs_tex_decode.cpp) · [Decoder regression](tools/texdump/main.cpp)

| Replay section | Average fps before → after | 95th-percentile frame time before → after |
| --- | ---: | ---: |
| Seattle attract, ticks 100–1399 | 74.9 → 104.3 | 28.28 → 12.52 ms |
| Seattle slow shot, ticks 995–1089 | 39.6 → 89.0 | 28.75 → 12.25 ms |
| Special Stage Route 5 Wet II attract, ticks 100–1399 | 83.8 → 109.4 | 21.00 → 11.21 ms |
| Six-car Midfield recording, ticks 100–949 | 67.6 → 97.4 | 15.29 → 10.62 ms |
| Same Midfield recording, FSR Quality and 300% draw distance | 55.7 → 92.1 | 18.46 → 11.20 ms |

These are presented frames on the physical 3840×2160, 120 Hz HDMI output with a 120 fps cap. The saved settings used FSR Performance at 1920×1080 input, full reflections, all car reflections, original replay depth of field, Always Best LOD and 100% draw distance. The Quality test used 2560×1440 input. Frame times came from the game's frame monitor during real-time playback. The sampler read the simulation tick every 75 ms. Both builds used a fixed camera seed, full audio simulation, dummy audio output and validation disabled. Loading was outside the sampled windows. The Seattle window had 323 frames above the 16.67 ms budget before and one of 2,261 after. The wet window had 392 before and zero of 2,373 after. In the Midfield Quality stress case, all 789 baseline frames exceeded the budget and all 1,306 frames on the installed build met it.

Separate fixed-tick captures of v0.1.1 and the installed build compared four 1280×720 frames of PAL S-5 across a camera cut with FSR off and again with FSR Performance. Three 3840×2160 Seattle frames used FSR Performance. All eleven RGBA game screenshots matched v0.1.1 byte for byte with matched temporal inputs. The scene color, depth and motion-vector buffers supplied to FSR also matched at six sampled frames in each scene.

In PAL S-8, the sun first appeared at tick 654. Both the RGBA frame and the entire flare visibility strip matched the baseline at ticks 654 and 655. The mirrored destination-alpha model fixture read the expected pixel value `0x80000080`. [Vulkan model regression](tools/vulkan/models.cpp)

#### PAL attract rotation

Each of the ten PAL attract entries ran from its original title-screen entry point on the installed build, using the same 4K FSR Performance settings. The table covers ticks 100–1399 of each event after loading, with 22,732 presented frames in total. Four frames exceeded the 16.67 ms budget. Seattle and Tahiti Maze each had one. Grand Valley Speedway II had two near tick 1165, measuring 16.96 and 16.71 ms. The longest frame across the ten windows was 17.39 ms on Tahiti Maze.

| Event | Average FPS | p95 frame time | Frames over 16.67 ms |
| --- | ---: | ---: | ---: |
| Seattle Circuit (Formula) | 104.3 | 12.52 ms | 1 / 2,261 |
| Swiss Alps | 120.0 | 8.52 ms | 0 / 2,603 |
| Tokyo R246 | 115.7 | 10.11 ms | 0 / 2,509 |
| Special Stage Route 5 Wet II | 109.4 | 11.21 ms | 0 / 2,373 |
| Seattle Circuit | 96.5 | 13.70 ms | 0 / 2,091 |
| Tahiti Maze | 92.7 | 12.75 ms | 1 / 2,011 |
| Special Stage Route 11 | 111.2 | 12.64 ms | 0 / 2,412 |
| Côte d’Azur | 119.3 | 8.93 ms | 0 / 2,587 |
| Grand Valley Speedway II | 85.2 | 13.53 ms | 2 / 1,847 |
| Trial Mountain Circuit | 94.0 | 13.29 ms | 0 / 2,038 |

#### Native 4K without upscaling

On 2026-12-06 the same replays ran at 3840×2160 with FSR off. GPU time per frame was the same at 1920×1080 and 3840×2160 (10.8 and 10.9 ms on Grand Valley), so pixels were not the limit. Each frame ended and restarted its render pass 150 to 1,640 times to copy the target for a draw that reads it. One restart cost about 7.6 µs of GPU time on the RX 9070 XT. The copied pixels added little: 257 million a frame in Seattle cost 0.4 ms. A barrier inside the pass cost about 0.6 µs.

- **Heat haze and rain.** Each drop is four triangles that texture from the surface they draw into, about 1,480 per frame, with one copy each. They now wait in a queue and are drawn in waves. A triangle joins the first wave whose snapshot already holds every earlier write it can sample, and it keeps its order against any triangle it overlaps. One refresh serves a wave, and triangles with equal state share a draw. [Queue](src/engine/pgl/vulkan/gs.cpp)
- **Destination reads.** DATE and C = Ad draws (reflections on cars and wet roads) read the target at the pixel they shade. Where the device has `dynamicRenderingLocalRead`, the snapshot is attached beside the target. The same rectangle is copied by a draw inside the pass and the shader reads it as an input attachment. Other devices keep the copy between passes. [Targets](src/engine/pgl/vulkan/targets.cpp)
- **Clipper.** Every model triangle ran the 21-vertex geometry stage. A batch whose box lies inside all six clip planes now uses `vs_vu1_direct`, and one that lies entirely beyond a plane is not sent. The first attempt at the vertex-only path differed from the two-stage path by one level in about 30 pixels of a 4K frame. Two things caused it, and both are now written out in the shader. The driver fuses the clip-position products when a geometry stage follows and keeps them separate when the vertex stage outputs the position. It also moves the pixel shader's colour bias in front of interpolation when no geometry stage is in between. [Batch test](src/engine/pgl/vulkan/models.cpp) · [Shader](src/engine/pgl/native/shaders/pgl.hlsl)

| Replay, ticks 370–1419 | Average fps before → after | p95 frame time before → after | GPU time per frame before → after | Pass restarts per frame before → after |
| --- | ---: | ---: | ---: | ---: |
| Seattle Circuit (Formula) | 105.1 → 119.8 | 12.65 → 8.62 ms | 7.87 → 6.17 ms | 248 → 60 |
| Swiss Alps | 120.0 → 120.0 | 8.64 → 8.59 ms | 6.19 → 5.79 ms | 152 → 55 |
| Tokyo R246 | 116.0 → 119.9 | 10.30 → 8.64 ms | 7.01 → 5.68 ms | 241 → 57 |
| Special Stage Route 5 Wet II | 111.4 → 119.2 | 11.57 → 8.66 ms | 6.90 → 5.71 ms | 272 → 97 |
| Seattle Circuit | 97.3 → 118.3 | 13.80 → 9.02 ms | 9.03 → 6.55 ms | 383 → 88 |
| Tahiti Maze | 95.0 → 120.0 | 12.04 → 8.51 ms | 9.48 → 5.70 ms | 1,465 → 78 |
| Special Stage Route 11 | 107.5 → 118.9 | 13.09 → 8.91 ms | 7.51 → 5.86 ms | 325 → 110 |
| Côte d’Azur | 119.2 → 120.0 | 8.99 → 8.52 ms | 6.16 → 5.35 ms | 201 → 48 |
| Grand Valley Speedway II | 84.4 → 119.9 | 13.30 → 8.65 ms | 10.87 → 5.75 ms | 1,641 → 119 |
| Trial Mountain Circuit | 95.4 → 119.8 | 13.20 → 8.71 ms | 9.70 → 5.59 ms | 1,633 → 84 |
| Six-car Midfield recording | 103.0 → 120.0 | 10.78 → 8.55 ms | 8.31 → 5.80 ms | 257 → 47 |

Both builds used the PAL disc, a 120 fps cap, full reflections, all car reflections, original replay depth of field and Always Best detail. The slowest 100-tick window was 72.1 fps before (Seattle Circuit, ticks 800–899) and 110.0 fps after (Route 11, ticks 400–499). That Seattle shot issues about 6,400 model batches. Its GPU and CPU times are both near 8 ms per frame. With FSR Performance the same three replays measured 105.4 → 119.9, 97.7 → 119.4 and 86.4 → 119.8 fps. The first runs after the update compile the new pipeline variants. Frames of 32 to 37 ms appeared in the first two Route 5 runs, two and then one, and in none of the next four.

The final 3840×2160 picture was captured at 78 fixed ticks across 13 replays with the camera seed, tick step and interpolation pinned. With `RADV_DEBUG=nohiz` all 78 matched the previous build byte for byte, as did six frames with FSR Performance. With driver defaults 71 matched. The other seven are in Tokyo, Tahiti Maze and Trial Mountain. In Tokyo and Tahiti Maze the previous build also differs between its own runs: with Mesa 26.3.1's hierarchical Z on this GPU, 16-pixel blocks change from run to run, a few hundred to a few thousand pixels in a frame. With it off, four runs of the previous build gave the same five frames. The Trial Mountain frame differed in one of ten runs of the new build and in none of eleven runs of the previous one. That frame was not kept, so its cause is not established. Both builds give the same picture there with hierarchical Z off. All 24 CTest cases passed, and the game ran three scenes under synchronization validation without a message. In the US S-5 comparison both builds gave the same PCSX2 Software figures at all seven checkpoints, and their fields and 21 scene and reflection buffers were identical.

**Hierarchical Z.** On RDNA 4 cards with RADV the game now adds `nohiz` to `RADV_DEBUG`, so the picture no longer changes between runs. It creates its Vulkan instance, looks for a Vulkan 1.4 device whose name contains `RADV GFX12`, and creates the instance again with the option set. Other drivers and older Radeon cards keep their defaults, and `GT3PC_RADV_HIZ=native` keeps the driver's default here too. With no `RADV_DEBUG` in the environment all 78 frames matched the previous build's `nohiz` frames, and Tokyo and Tahiti Maze matched in a second run. With the opt-out, three of five Tokyo frames differed again. All 24 CTest cases passed, and a Grand Valley run under synchronization validation gave no message. [Instance setup](src/platform/vulkan/context.cpp)

The switch costs GPU time: 0.01 to 0.24 ms per frame over a replay (0.2 to 3.7%), and 0.49 ms in the heaviest Seattle Circuit shot (7.87 → 8.36 ms, three interleaved runs each). The eleven replays average 116.3 to 120.0 fps with it off. Seattle Circuit is the lowest: 116.3 to 117.2 fps in four runs, against 116.8 to 118.8 with hierarchical Z on. Its heaviest shot (ticks 700–899) ran at 107.3 to 110.3 fps in four runs, against 108.5 to 115.5.

### Repeated texture hashing and PAL rally dust

The Linux Vulkan renderer reuses a texel hash across draws while the pages covering that texture are unchanged. An overlapping upload or a replacement Tex1 source triggers a fresh scan. Palette hashes follow the shared GS CLUT revision and palette bank. Rebased textures still reach the same decoded image when their contents match. The texture-key suite covers packed writes through another format, wraparound at 4 MiB, unrelated uploads, region-repeat, source replacement and palette changes. [Vulkan texture keys](src/engine/pgl/vulkan/texture_key.cpp) · [Regression checks](tools/vulkan/texture_key_test.cpp)

On the RX 9070 XT, the PAL Tahiti R-8 demonstration at 3840×2160, 120 Hz output and full reflection detail reused 524,679 texel hashes and computed 134,926, avoiding 79.5% of scans. The old and new builds averaged 18.1 and 18.0 presented frames per second over approximately 31 seconds each, including startup. Both used the same replay and settings with screenshots disabled and PCSX2 paused. Full-detail 4K rally frame time remains open. PipeWire recorded zero errors on the game stream in these two runs. The reported crackle remains open.

On Smokey Mountain, PCSX2 2.8.2 rendered the PAL R-2 Corolla demonstration at 50 Hz using software GS. Replaying a GS dump with just the smoke strips suppressed isolated the dust behind the car and the ground visible beneath it. The native renderer previously drew every intermediate frame using the latest particle pose, even while the camera and car were interpolated. It now interpolates particle height, size, rotation and opacity at the same time as the view. Newly emitted particles fade in from zero opacity and recycled slots start with the new emission. [Race smoke](src/game/effects/T173_race_smoke.cpp)

At R-2 replay ticks 210, 220, 230 and 240, all four smoke packets and all eight pre- and post-smoke fields matched the earlier fixed-tick native capture byte for byte. At ticks 210 and 220, sampling halfway between ticks changed the dust geometry and pixels while preserving the incoming scene and simulation state. The PAL S-5 wet replay also reproduced all 12 saved reflection and scene buffers around its first camera cut. Other rally attract shots and sustained 4K/120 fps remain open. To repeat the dust check on an available KMS display, run `python3 tools/verify_x64_smoke.py /path/to/pal-install`. [PAL smoke regression](tools/verify_x64_smoke.py)

### Race-entry environment texture lifetime

During the latency tests, some warm-ups exited at race entry with `Invalid GS texture format`. The car-icon pass had left its stack-allocated environment texture table selected. When the first course reflection selected a secondary texture, the reused stack held a host address in the GS TEX0 register slot. In the failing trace its pixel storage mode was `0x08`. The icon, showroom and prize-car passes now clear the environment binding after their last model draw. [Car-icon draw](src/game/car/model/T184_car_icon_maker.cpp) · [Texture table selector](src/engine/pgl/pgl_prim.cpp)

The Arcade race-entry regression checks the selector as the first course reflection begins. It caught the stale table after all six icons on the pre-fix x64 build. The fixed x64 and i686 builds both reached that point with the selector clear. This catches the lifetime error even when the reused bytes happen to encode a valid texture format. [Live race-entry regression](tools/model/check_race_entry.gdb)

The fixed x64 build also replayed S-5 on Special Stage Route 5 Wet. At seven sampled ticks around the first two camera cuts, all 21 scene and reflection buffers and all seven final fields matched the earlier native capture byte for byte. Both cuts aligned with the saved PCSX2 software recording at frames 388 and 749, with a vertical offset of zero rows. [S-5 comparison runner](tools/verify_pcsx2_replay.py)

## Using PCSX2 as a reference

PCSX2’s DMA code reads a PS2 address word, selects main RAM or scratchpad and returns a host pointer. For GT3’s native data, the corresponding boundary is the owning allocation. File records use their saved bases, and generated VIF parts use offsets from the start of each packet. Those offsets still resolve when the complete packet moves. [PCSX2 DMA address translation](https://github.com/PCSX2/pcsx2/blob/3428caf4004baaba2563d28d4e48b17d87877d3a/pcsx2/Dmac.cpp#L149-L175) · [GT3 generated packet writer](src/game/car/model/T448_strip_builder.cpp)

The PCSX2 scalar VIF unpacker also provides an independent check on which lanes an UNPACK writes or preserves. The strip and wheel fixtures exercise scalar strip lengths, three-component positions and normals, masked two-component texture coordinates, and unsigned four-component colors. The verification history records the comparison. [PCSX2 scalar VIF unpacker](https://github.com/PCSX2/pcsx2/blob/3428caf4004baaba2563d28d4e48b17d87877d3a/pcsx2/Vif_Unpack.cpp#L22-L96)

## Reproduce the component checks

Game-facing acceptance uses the original disc in PCSX2 Software. The S-5 test runs a single native build with debug symbols against a retail recording. [Run the PCSX2 regression](README.md#retail-replay-regression)

The historical disc, model, texture and wheel investigations below also include optional developer tools for bisecting changes between native revisions. In those examples, `/path/to/reference` is the other checkout. They compare implementation details such as relocated words, draw packets and intermediate framebuffers.

On x86-64 Linux, use CMake 3.25+, Ninja, a native C/C++ toolchain, libdrm/GBM development files, EGL headers, the Vulkan 1.4 headers and loader, glslc, DXC and spirv-val. The GPU checks also need a KMS console, a compatible driver and native Vulkan validation layers.

```sh
cmake --preset linux-x64
cmake --build --preset linux-x64 -j
ctest --test-dir build/linux-x64 --output-on-failure
file build/linux-x64/bin/vulkan_test build/linux-x64/bin/mdldump
```

Run the four presentation checks sequentially from the KMS console. Each command compares GPU pixels with expected values and writes the final frame.

```sh
for mode in game-shaders commands vu1 effects; do
    build/linux-x64/bin/vulkan_test "--$mode" --output "/tmp/gt3-x64-$mode.ppm" || exit 1
done
```

To compare the wheel assemblies, point `A` and `B` at distinct extracted cars and `BRAKES` at the extracted `race/brake.bin` from the same disc. The fixture draws A at 21.5 degrees and at rest, then B and A at 21.5 degrees. Each load reuses the same address. It checks that both wheels change with spin, the body holds steady, B changes the frame and the final A matches the first. Omit `--brakes` to capture the same view with just the tires and rims.

```sh
A=/path/to/cars/day/am0006
B=/path/to/cars/day/lo0024
BRAKES=/path/to/race/brake.bin
build/linux-x64/bin/vulkan_test --cars "$A" "$B" --brakes "$BRAKES" --output /tmp/gt3-am.ppm
build/linux-x64/bin/vulkan_test --cars "$B" "$A" --brakes "$BRAKES" --output /tmp/gt3-lo.ppm
```

For model parity, run the reference and candidate versions of `mdldump` on the **same input path**, using `--exact` and the same output basename in separate directories. Compare the OBJ, MTL and statistics files. The OBJ embeds the input path and the material filename.

## Verification history

### 2026-12-02 — first Linux x64 component build

- Reference source for the original 32-bit asset tools was `4f06ae8`. Content came from the US PBPX-95503 v1.10 disc. The six samples below produced byte-identical OBJ, MTL and statistics files. All 1,487 VIF packet counts matched their headers, with zero decoder warnings. AddressSanitizer and UndefinedBehaviorSanitizer also passed on those six inputs and the address-resolution fixture.
- The x64 and reference 32-bit texture tools produced 1,085 byte-identical PNG files across the car, wheel, course preview and pylon with `--mips --variations`.
- On a Radeon RX 9070 XT with RADV at 1920×1080 KMS, the four x64 Vulkan fixture captures matched the corresponding i686 captures byte for byte. Vulkan validation reported zero errors and zero warnings.
- The rebuilt i686 game booted the same disc, opened the intro movie, captured a 3840×2160 frame and exited after a 16-second run with isolated settings and saves.
- Both Linux presets passed their six registered CTests. The x64 suite covers asset addresses, texture-cache identity, scheduler behavior, model and texture decoding, and the metrics exporter.

| Disc asset | VIF packets |
| --- | ---: |
| `cars/day/am0006` | 51 |
| `wheel/am0006` | 10 |
| `courses/US/L_akasaka1` | 1,415 |
| `menu/course/akasaka.cdt` | 2 |
| `gadget/pylon.mdl` | 8 |
| `race/flare.bin` | 1 |

### 2026-12-02 — car reload and generated strip packets

- The US v1.10 `cars/day/am0006` and `cars/day/ho0022` diagnostic captures matched byte for byte between x64 and i686 on the same 1920×1080 KMS display. Each car returned to its original pixels after the other occupied the same address. Both runs reported zero Vulkan validation errors and warnings.
- Inside the running i686 game, both car files went through `carmodelfile_relocate` twice and then through the loader again after copying to a different aligned allocation. The wheel work area landed at its expected address in both copies. The x64 reload check also rendered these relocated copies with byte-identical captures for both cars.
- All seven sampled assets still produced byte-identical OBJ, MTL and statistics files against the original i686 exporter at `4f06ae8`. The additional car `ho0022` contributed 48 packets, 10,239 vertices and 7,781 triangles with zero decoder warnings.
- The T448 regression spans three VIF blocks for one 130-vertex strip, followed by a separate four-vertex brake-style packet. The i686 adapter matched all 4,624 compared bytes from the original writer, including VIF payloads and the part tables with addresses normalized for comparison. The native test moves the completed packets before decoding them.
- A separate x64 harness ran the upstream PCSX2 scalar UNPACK functions on those four VIF blocks with the fixture’s mask and external brake positions. The game decoder matched all 138 emitted vertices in position, normal and texture coordinates, plus the GIF primitive and strip lengths. The repeated vertices join adjacent strip blocks. This comparison covers the unpack stage. A full PCSX2 race or GS capture comparison is open.
- Both Linux presets passed seven CTests, including the generated packet, car bounds and command lifetime checks. The x64 strip and asset tests also pass under AddressSanitizer and UndefinedBehaviorSanitizer.

### 2026-12-02 — generated tires and posed brakes

- The unchanged i686 game at `f9951b0` supplied the packet and position reference. Four tire configurations covered ordinary and F1 geometry, mirrored UVs, bevels, inner faces, shadows and 8-, 12- and 18-segment circles. Two brake orientations covered the disc and caliper at nonzero spin, caliper angle and clearance adjustment. The x64 output matched all 21,344 reference bytes. Both builds use the game’s original single-precision sine and cosine routine for tire and brake rotations. The CPU regression checks those fingerprints, decodes the packets and verifies the recorded poses after overwriting the source and copying the command list.
- The rebuilt i686 game also ran `RaceTireModel::build` on the relocated `am0006`, `lo0024`, `li0002` and `cs0003` car files with the disc’s GTBR brake file. Across the three race detail levels, all 42 packets matched the previous game executable after normalizing part addresses. The comparison covered 58,240 bytes. Both executables continued through startup and exited normally.
- An independent x64 harness passed those 42 race models through the scalar UNPACK functions from the pinned PCSX2 source. Across 72 VIF blocks, all 2,130 vertices matched the native decoder for position, normals or colors, and textured UVs. GIF primitive settings and strip lengths also matched. The brake quads used captured i686 XYZ inputs. [PCSX2 scalar VIF unpacker](https://github.com/PCSX2/pcsx2/blob/3428caf4004baaba2563d28d4e48b17d87877d3a/pcsx2/Vif_Unpack.cpp#L22-L96)
- At 1920×1080 on the same RADV GPU, x64 and i686 produced byte-identical captures of six US v1.10 cars with zero Vulkan validation errors and warnings. The samples were `am0006`, `ho0022`, `lo0024` (F1), `li0002` (mirrored, separate axle models), `cs0003` (rear disc without a caliper) and `ho0068` (side-selected wheel variation). The previously relocated copies of `am0006` and `ho0022` also matched their originals on x64.
- Enabling brakes on `am0006` changed 22,977 pixels in the front wheel view and 21,626 in the rear, while the body view matched exactly. Both axle views also changed on `li0002` and `cs0003`. Each fixture run checks the stationary and rotating poses separately so a cached wheel image cannot pass the spin check.
- Both Linux presets passed eight CTests. The x64 geometry and asset bounds checks pass under AddressSanitizer and UndefinedBehaviorSanitizer. [Wheel geometry regression](tools/vulkan/wheel_geometry_test.cpp) · [Native car fixture](tools/vulkan/car.cpp)

For each subsequent port, update the affected row and append the build, content or fixture, and observed comparison to the verification history.


### 2026-12-02 — standalone game and Arcade driving

- Built `gt3pc_vk` as ELF64 x86-64 with the Linux x86-64 dynamic loader. The test host used Clang 23, an AMD Radeon RX 9070 XT, RADV and a KMS console. The mounted US PBPX-95503 v1.10 image supplied 5,333 files. Tests used separate save and settings directories.
- A bounded 75-second run accepted Start and Confirm, traversed the Arcade menus and ran a six-car, two-lap race. A 3840×2160 capture showed the player on lap one and the game exited normally.
- In a subsequent race, the driver’s accelerator input moved the local player from rest. At one sample the player reached 31.846 m/s and 322.335 m along the lap. The digital speed, gear, tachometer and speedometer rendered in their expected locations after checking them against the i686 HUD. The timer, mirror, minimap and rival cars were visible.
- The final executable also ran directly from the console for 62 seconds, navigated into Arcade, captured the race and exited with status zero.
- Leaving the title idle started a rally attract demonstration. After correcting the on-disc palette channel and key sizes, the game completed a 130-second run with moving cars, dust, trackside cameras and clean shutdown.
- The `linux-x64-game`, `linux` and `linux-x64` test suites each passed eight tests. The standalone test suite exercises both native Linux host services and the scheduler with guarded low-address game stacks.

To repeat a bounded Arcade run on this release, add `--run-for 75 --capture-on-exit` to the launch command. Press Enter to skip the opening, then Z to confirm the Arcade selections and accelerate once the race starts. Screenshots are written under `$XDG_DATA_HOME/gt3pc/screenshots` (normally `~/.local/share/gt3pc/screenshots`).

### 2026-12-02 — disc layouts, sound and movie parity

The source disc was US PBPX-95503 v1.10. The installed PCSX2 2.8.2 game database identifies PBPX-95503 as the NTSC-U PS2 bundle. The i686 executable served as the reference for decoder output and media clocks. A separate 70-second native x64 run with isolated settings opened SDL/PipeWire, played menu movies, entered an Arcade race and captured lap 1 at the start/finish line.

| Operation | Observed agreement |
| --- | --- |
| ENGN RPM sweep and release | 408,000 stereo frames at 48 kHz, byte-identical. |
| INST/SEQG menu music, entry 0 | 576,000 stereo frames at 48 kHz, byte-identical. The sequencer reached 26 simultaneous voices. |
| ADS race music | Two 60-second runs produced 2,880,000 identical stereo frames each. The pause at 2 s, resume at 4 s, end status and loop wrap matched on the game's reported stream clock. |
| Opening PSS | 6,796 frame records at 29.97 fps and 9,952,768 identical stereo frames at 44.1 kHz. First video and audio PTS both equalled 3,995 on the 90 kHz clock. Four decoded pictures matched byte for byte. |
| Silent menu PSS | 720 frame records across two 360-frame passes at 30 fps. The second pass continued the display clock, with zero audio frames. Three decoded pictures matched byte for byte. |

Each movie trace records display order, loop index, picture PTS, presentation time in microseconds and cumulative decoded audio frames. Both decoders reported zero demux errors, concealed macroblocks and skipped pictures. These measurements cover the game’s media timeline. Display scanout and audio-device latency require an external measurement. The Linux host test also opened a generated one-second H.264/AAC replacement and checked 30 ordered video frames and stereo AAC decoding on both architectures. [Movie decoder and timing output](tools/pssdump/main.cpp) · [Sound driver harness](tools/sndtest/game_side.cpp)

To repeat the disc comparison, build the game with testing enabled in each checkout, then pass an extracted `GT3.VOL` from this revision. The script extracts its fixtures into a temporary directory and checks both executables. The `disc_layout` and `movie_decoder` CTests can also run without a disc.

```sh
cmake --build --preset linux-x64-game --target disc_layout_test sndgame pssdump
python3 tools/verify_x64_disc.py --reference /path/to/reference/build/linux-x64-game/bin /path/to/GT3.VOL
```

### 2026-12-02 — game model loading and drawing

The comparison used four cars from the US v1.10 disc, including both the day and night versions of `am0006`. Each run relocated the car from disc, attached its body with `CarModel::setModel` and drew through `CarModel::draw`, the GTM1 command interpreter and the direct Vulkan renderer. It used the disc’s race reflection texture. Each of the 45 corresponding 640×448 PNG captures matched byte for byte between i686 and x64 on the same RADV GPU. Vulkan validation reported zero errors and warnings in both builds.

| Change from the reference pose | Observed on both builds |
| --- | --- |
| Switch paint | The day `am0006` changed 58,587 pixels and its night version changed 58,563. A single-paint car kept its original image. |
| Light the brake lamps | The day `am0006` changed 511 pixels, `ho0022` changed 567 and `li0002` changed 1,013. |
| Fade the environment reflection | The day `am0006` changed 27,201 pixels. |
| Select the middle or far level of detail | The day `am0006` changed 57,878 and 69,112 pixels respectively. |
| Rotate the camera | The opposite three-quarter view of the day `am0006` changed 111,273 pixels. |
| Advance the model animation | After 21 animation ticks, 2,537 pixels changed on `la0008`. Restoring the starting state reproduced the original capture on all five files. |

The Vulkan renderer now uses the model’s packet order to draw coincident surfaces, including a brake-light overlay on a lens. The disk-free `model_packet_layers` test checks overlapping triangles, winding order, duplicate packets, reloading and the depth adjustment. It also passed on x64 with AddressSanitizer and UndefinedBehaviorSanitizer. The Vulkan VU1 test submits two coincident packets under a strict greater-than depth test. On both architectures the red channel read 127 with the lens alone winning the test, 0 with the overlay registered, and 127 again after reloading its packet. The frame and subpacket headers also have size and offset assertions for their 16-byte DMA slots.

In a six-car Arcade race, both architectures reached the same body through `RacePS2Base::drawCars`, `RaceCarModel::drawBody` and `CarModel::draw`. Its ModelSet had 7 parts, 47 packets, 9 materials and 15 colors. Both selected paint 12 and submitted part 0 with the diffuse VU1 program (0x185). Both final 66-second runs switched to chase view, captured the player car at 3840×2160 and exited normally with Vulkan validation enabled and no validation messages. The live comparison checks the draw path. The controlled comparison above checks exact pixels.

The race also exposed a wheel-face register read before initialization. The level-two wheel still submits its hexagon facing away. It now binds the still face before culling. The disc driver checks the entire register block against the selected wheel texture after starting the slot with a sentinel. A separate Vulkan readback test covers the race post-processing pass that reuses a source address for a smaller output. All three color channels retained their original values. The Linux launcher now waits for the Vulkan queue and holds the render lock through process exit so a model draw cannot race the validation layer’s teardown.

To repeat the image comparison, build the two game drivers, then run them sequentially on a KMS console with Vulkan validation installed. Pass `--output DIRECTORY` to keep all captures.

```sh
cmake --build --preset linux-x64-game --target model_draw_test
python3 tools/verify_x64_models.py --reference /path/to/reference/build/linux-x64-game/bin/model_draw_test /path/to/GT3.VOL
build/linux-x64/bin/vulkan_test --vu1
build/linux-x64/bin/vulkan_test --effects
```

### 2026-12-02 — wet-road reflections and replay camera cuts

The US v1.10 S-5 licence recording (`demo/L0S0005`) drives one car on Special Stage Route 5 Wet. The test loads the recording from the disc image and plays it through the same race code as a saved replay. On the same RADV GPU it compares three 640×448 RGBA buffers at each tick. It reads the race target immediately before the wet-road pass, immediately after it, and after drawing the cars, lamps and particles. Both executables use the same camera random seed and advance one simulation tick per draw under GDB. Ticks are relative to the opening shot. The settings and saves for each run live in a separate directory. [Replay comparison runner](tools/verify_x64_replay.py)

Each of the 63 x64 captures matched the corresponding i686 capture byte for byte. Vulkan validation emitted no messages in the six runs. The table counts pixels whose RGB value changed during the wet-road pass. At tick 301 the rear lights cast a red reflection behind the car. Switching from the original resolution to half resolution changed 75,781 pixels in the resulting image. Switching from half to full changed 43,644.

| Replay tick | Main view | Original resolution | Half resolution | Full resolution |
| ---: | --- | ---: | ---: | ---: |
| 47 | Opening shot | 103,431 | 103,516 | 103,521 |
| 301 | Last frame before first cut | 125,400 | 125,376 | 125,463 |
| 302 | First cut | 31,968 | 31,977 | 31,976 |
| 303 | Next frame | 31,854 | 31,789 | 31,825 |
| 662 | Last frame before second cut | 57,273 | 57,069 | 56,895 |
| 663 | Second cut | 83,723 | 83,931 | 83,867 |
| 664 | Next frame | 83,731 | 83,922 | 83,917 |

The director reused camera type 1 at both cuts. The first draw of each new shot kept only its own pose. The next tick could blend again. The interpolation code now compares the complete host camera pointer, mount, custom view and the director’s cut serial. The serial survives the next simulation update clearing the one-tick change flag. An uncapped x64 replay on the 60 Hz display reached 5 measured cuts with fractional interpolation active. Each cut drew the new pose with zero interpolation lag, and the next measured draw blended within that shot. The disk-free regression test also exercises same-tick switches, independent view histories and two x64 camera identities with equal low 32 bits. [Camera regression test](tools/linux_host/replay_camera_test.cpp)

The cockpit camera now reads each four-byte body packet address before decoding the geometry for the driver’s head. Both builds recovered the same eye position (0.35, 0.90, 0.07 m) in the S-5 car. A separate live x64 Arcade run on the wet course reached the mirrored car and lamp draws. A 38-second x64 run of the stock two-car Grand Valley recording (`demo/replay_demo01`) also reached director cuts, captured a frame and exited normally.

The automated S-5 regression now compares the two retail cuts and the corresponding native fields using PCSX2 Software. To play the stock recording interactively, run the game on KMS. [Retail regression](README.md#retail-replay-regression)

```sh
build/linux-x64-game/bin/gt3pc_vk --data /path/to/installed-game --new-game --test-replay demo/L0S0005
```

### 2026-12-02 — reverse wet-road reflections and replay target changes

The native x64 Arcade game recorded four cars on reverse Special Stage Route 5 Wet (`r_route5`, course ID `0x35e57f96febd32b8`). Two independent x64 runs each recorded 751 input frames. The original and full reflection settings used the first recording. The half-resolution test recorded a fresh race. The test closed the live recorder and called the memory-card replay serializer, then loaded the result in a temporary disc installation on i686 and x64. Four D-pad presses went through the replay’s rank-based target selection. Both games followed cars 0, 3, 2, 1 and 2 in that order. The camera request, resolved entry and drawn view agreed at each cut. [Reverse replay runner](tools/verify_x64_reverse.py)

Two bugs affected the transition. With two simulation updates between draws, the director cleared every fade request before the renderer consumed it. The race now starts the timer on the requesting tick and captures the last presented frame once. On the first draw after each switch the timer read 59/60 with one update per draw and 58/60 with two. The new shot started with one camera pose and resumed interpolation history on the following draw.

Vulkan also wrote RGB when storing the previous shot in the spare high bytes of the two display buffers. That cleared the incoming picture on the cut frame. The split now preserves the RGB channels and publishes the high byte for indexed reads. A disk-free GPU fixture checks the pixel in each overlapping framebuffer, including the one used as the source. Both architectures passed at native and scaled sizes with zero Vulkan validation errors or warnings. [Vulkan effects fixture](tools/vulkan/effects.cpp)

On each replay run, the test compares the 640×448 RGBA scene before reflections, after reflections and after cars and effects at 15 ticks. It also reads the 640×224 RGB presentation buffer before and after compositing, plus the previous presented picture on each target change. Each color channel of the first blended frame must be closer to the outgoing shot than the incoming shot. All 270 reverse-course scene buffers matched byte for byte. Of 204 presentation-buffer comparisons, 159 were byte-identical. Each of the other 45 differed at one pixel by one level in an 8-bit color channel. A separate readback traced the difference at tick 201 to the lens-flare draw. At pixel (543, 7) both builds read RGB (25, 25, 29) immediately before the flare. After it i686 read (26, 26, 30) and x64 read (26, 27, 31). The same maximum difference held at all three reflection resolutions. Vulkan validation reported no messages.

| Reverse-course comparison across the three reflection settings | One simulation tick per draw | Two simulation ticks per draw |
| --- | ---: | ---: |
| Wet-road and car scene RGBA buffers identical | 135 / 135 | 135 / 135 |
| Presentation RGB buffers identical | 81 / 102 | 78 / 102 |
| Target changes that captured the outgoing shot exactly once per build | 12 / 12 | 12 / 12 |

Run on a KMS console with the two game builds, GDB, Pillow and Vulkan validation. By default the runner creates a disposable x64 Arcade recording and checks the original reflection setting at both tick rates. Use `--detail half` or `--detail full` for another resolution. Use `--recording` to play the same saved input again. The runner uses isolated settings and save directories throughout.

```sh
python3 tools/verify_x64_reverse.py --reference /path/to/reference/build/linux-x64-game/bin/gt3pc_vk /path/to/installed-game --output /tmp/gt3-reverse
python3 tools/verify_x64_reverse.py --reference /path/to/reference/build/linux-x64-game/bin/gt3pc_vk /path/to/installed-game --detail full --recording /tmp/gt3-reverse/live/recording.bin
```

### 2026-12-02 — textures, palettes and fonts

The US PBPX-95503 v1.10 disc supplied 23 menu and HUD image packs, including the BR, FR, GR, IT, JP, SP and US directories. The two texture tools produced byte-identical PNGs for all 2,858 named images. Nine packs use 32-byte directory entries and 14 use 64-byte entries. The game's T506 loader found all 2,079 names in those 14 packs at both load addresses. For the KNJI font, an independent unpack of both raw disc palettes and every 22×22 glyph matched all 7,318 cells from both tools. [Texture comparison](tools/verify_x64_textures.py) · [Disc loader comparison](tools/verify_x64_disc.py)

On a Radeon RX 9070 XT with RADV, GDB drove the font and Tex1 entry points inside the S-5 replay. The i686 and x64 games produced 21 byte-identical 640×448 RGBA framebuffer pairs. Each run used an isolated installation marker, settings and saves.

| Capture | Frame pairs | What the runner checks |
| --- | ---: | --- |
| Disc bitmap text | 4 | Four system faces and five HUD faces, accented Latin, three distinct Japanese characters, a repeated kanji cell and a Latin digit before and after Japanese text. Switching palettes within a line matched explicit flushes and switching back restored the original pixels. |
| FreeType replacement text | 4 | DejaVu Sans for the nine Latin faces and Noto Sans CJK Regular for Japanese. Both palettes matched across builds and the replacement glyphs differed from the disc glyphs. |
| Laguna Seca | 8 | Two 16-color channels and a 256-color channel across 47 texture bindings. The interpolated palette bytes matched the midpoint of the disc keys. A fractional draw pose matched the simulation step, and reset restored the initial framebuffer. |
| Route 5 | 5 | A 48-binding texture set with five channels. Stepping past a hold left the picture fixed, release changed visible lighting and reset restored the original image. |

Two fixes affect the rendered text. Selecting another palette on an open face now rebinds its texture. The GS decoder now keeps 16-bit and 32-bit palette entries in shared storage and reads them using the sampling texture's format. This preserves the original Latin colors across a Japanese glyph upload. PCSX2's GS implementation supplied an independent reference for the two halfwords of a 32-bit palette entry. [GS decoder](src/engine/pgl/native/gs_tex_decode.cpp) · [PCSX2 CLUT layout](https://github.com/PCSX2/pcsx2/blob/3428caf4004baaba2563d28d4e48b17d87877d3a/pcsx2/GS/GSClut.cpp#L246-L275)

The extended capture also exposed an exit race. The music worker could append to a sound queue while the main thread destroyed it. The queue now has the same process lifetime as the Linux game workers. Both architectures closed normally after the bitmap and replacement runs. The S-5 regression at normal reflection resolution matched all 21 scene buffers around both camera cuts.

Build the game and the x64 component preset in each checkout. Supply the disc installation and its extracted volume on a KMS console with GDB and Pillow. The two optional font arguments enable the replacement pass.

```sh
cmake --build --preset linux-x64 --target texdump
python3 tools/verify_x64_textures.py --reference /path/to/reference/build/linux-x64-game/bin/gt3pc_vk \
  --reference-texdump /path/to/reference/build/linux-x64/bin/texdump /path/to/installed-game /path/to/GT3.VOL \
  --latin-font /path/to/DejaVuSans.ttf --kanji-font /path/to/NotoSansCJK-Regular.ttc
```

### 2026-12-02 — standalone Vulkan packages

The Linux build retired the DXVK renderer and its vkd3d shader compiler. Both architectures then installed `gt3pc_vk`, the `gt3launcher` disc installer and a relative `gt3pc` symlink for existing shortcuts. Each package included the 18 compiled Vulkan shaders and its architecture's SDL3 and FFmpeg shared libraries. [Linux install rules](cmake/linux-install.cmake)

Installed each build into a separate prefix. On the RX 9070 XT, the installed `gt3pc --renderer-test` passed GPU readback on x64 and i686. The installed `gt3launcher --disc … --play` mounted US disc PBPX-95503 v1.10, entered the game and exited normally on both. The loader resolved SDL3 and the FFmpeg libraries from the corresponding install prefix.

The installed executables also matched all 21 texture, palette and font framebuffer pairs described above. Installing over an existing `bin/gt3pc` executable replaced it with the relative symlink.

### 2026-12-02 — generated wheel, brake and HUD packets in the S-8 replay

The US v1.10 S-8 race built its four wheels from the drivetrain's tire width, radius and sidewall height. The front tires were 255 mm wide and the rears 355 mm. All 44 generated VIF packets agreed with i686 across three packet detail levels, including every part's shader, quadword count and payload. The coarse wheel face had differed in its UV coordinates because Clang folded the six corner calculations using round-to-nearest. The builder now evaluates them with the game's active rounding mode. [Wheel packet builder](src/game/car/model/T449_race_tire_model.cpp)

The x64 wheel-clearance calculation previously skipped every triangle. The model walker now uses the same VIF view as the renderer. On the S-8 front wheel, both builds measured the backs of 55 radial bins at full detail and 58 at medium detail. The stock brake cleared the wheel by 72.3 mm. Moving its starting plane 100 mm toward the spokes in the debugger made both builds apply a 31.63 mm correction. Restoring the stock offset restored the original fit before drawing. [Wheel mesh walk](src/engine/gfx/pc_model_walk.cpp)

On a Radeon RX 9070 XT, the runner read the 640×448 RGBA race target immediately before and after the wheel draw at ticks 180, 245 and 420. The replay selected medium detail at tick 180 and full detail on the later views. The game submitted spinning wheels with 16 blur passes. Replaying the same frames with one draw setting changed isolated each effect. The table counts RGB pixels changed relative to the full-detail draw on the same frame.

| Wheel draw | Tick 180 | Tick 245 | Tick 420 |
| --- | ---: | ---: | ---: |
| Suppress ground shadow | 9 | 310 | 502 |
| Suppress recorded brake heat | 0 | 0 | 865 |
| Set brake heat to full | 0 | 761 | 951 |
| Disable tread blur | 44 | 2,066 | 3,046 |
| Disable both tread and wheel-face blur | 201 | 9,156 | 12,478 |
| Select medium detail | 295 | 12,256 | 17,681 |
| Select the textured hexagon | 363 | 12,985 | 20,132 |
| Select the distant cylinder | 360 | 13,115 | 21,269 |

All 60 wheel framebuffer pairs matched byte for byte across architectures, including alpha. With tread blur disabled on both sides of the comparison, wheel-face blur changed 9,432 RGB pixels at tick 420.

The round meter used to truncate the address of its embedded buffers on x64. The dial now aligns native pointers. When generated blocks live above 4 GiB, the writer retains the packet-local offsets and the decoder checks that each payload fits between the first block and the model header. A disc-free CTest rebuilds a native-stack meter through both slots, checks each triangle's color on both sides of the red zone and checks payload bounds. [Meter regression](tools/linux_host/meter_packet.cpp)

The replay built nine dial packets across its HUD objects. Seven HUD framebuffer pairs matched across architectures. Recoloring the RPM and speed marks changed 2,210 RGB pixels. Switching from the 200 mph scale to the 320 km/h scale changed 490 pixels on the speedometer. Switching back restored the original image. Vulkan drew the same image from separate buffers mapped above 4 GiB on x64 and again after the dials returned to their embedded buffers.

Both game builds passed all thirteen CTests, and the x64 component build passed nine. Replaying wet Route 5 at normal reflection resolution after these changes produced 21 matching scene buffers, including the frames immediately before and after camera cuts 302 and 663.

Build the x64 game in each checkout. Run the live comparison on a KMS console with GDB, Pillow and the US v1.10 disc installation. The optional output directory keeps the RGBA buffers, normalized packet fingerprints and debugger logs. [Replay comparison](tools/verify_x64_wheels.py)

```sh
python3 tools/verify_x64_wheels.py --reference /path/to/reference/build/linux-x64-game/bin/gt3pc_vk /path/to/installed-game --output /tmp/gt3-s8-wheels
```

### Retail software-renderer comparison

On 2026-12-02, PCSX2 2.8.2 booted the original US v1.10 disc (PBPX-95503, ELF CRC `8AA991B0`) with the US 1.60 BIOS. The emulator used its software GS renderer, original 4:3 aspect, automatic deinterlacing and no widescreen, no-interlacing or cheat patches. The native x64 game used the same disc on RADV at 640×480, 100% render scale and normal reflection resolution.

**Arcade menu.** Both games displayed Arcade Mode with Single Race selected. The reference was a 640×448 internal screenshot and the native image was a 640×480 game screenshot, box-filtered to 640×448 for comparison. Pixels with all three channels at least 180 placed the bounds of the bottom-left help within two pixels vertically and the disc logo within one pixel horizontally. The mean absolute RGB errors were 2.38/255 for the help region (x 35–270, y 385–434) and 4.05/255 for the logo region (x 467–612, y 385–434). The menu background is a movie and the two screenshots sampled different movie frames.

After the camera correction, three fresh Arcade screenshots placed the Single Race help text at the same bounds as the earlier native capture. The credits and logo cycled with the menu movie.

**S-5 demonstration.** From Simulation Mode, the License Center's Super License S-5 Demo played the Sprinter Trueno on Special Stage Route 5 Wet. The reference used a disposable emulator state with the 32 prerequisite B through IA medals set to bronze. The disc, executable and replay were original. PCSX2 captured 1,406 frames of lossless FFV1 video at 640×448 and 60000/1001 Hz. The x64 game loaded `demo/L0S0005` and sampled its 640×224 RGB field after the scene effects and before the HUD. Its existing GDB fixture fixed the camera seed and ran one simulation tick per draw.

| Camera transition | Native replay tick | PCSX2 video frame, zero-based |
| --- | ---: | ---: |
| Rear view of the car to the shot beside the red columns | 302 | 388 |
| Road signs to the shot along the concrete wall | 663 | 749 |

The runner matched the outgoing and incoming images for each cut separately and measured **361 NTSC fields between cuts**. The original US executable loads the pitch coefficient `0.4` in both `CameraRotDamper::start` and `update` (EE constants at `0x00350810` and `0x00350818`). The port had selected Lupo 2’s `0.14` for the trackside TV camera. The pitch bias scales inversely with zoom. Near level, the coefficient difference predicts about 39.7 rows at 640×448. Selecting the original aim moved the measured offset from **+40 to 0 rows at both incoming cuts**. Native 640×480 screenshots on ticks 303 and 664 also measured zero after resizing to 640×448. The comparison rejects offsets greater than two output rows (one native field line) at either cut and rejects the previous build at both. [Camera switch](include/game/enhanced/cameras_sound.h) · [Pitch damper](src/game/camera/T379_camera_rot_damper.cpp)

Across the seven checkpoints the mean absolute RGB error in the road band fell from 8.10–13.28/255 to 3.50–10.58/255. At the two incoming cuts it fell from 12.12 to 3.77 and from 8.20 to 3.67. The moving shots immediately before the cuts still give best-fit vertical offsets of +11 rows at tick 301 and −4 at tick 662 (positive means the native image is higher). Tracking between cuts and the contribution of reflection intensity and position to the remaining road error are open.

To repeat, select the Software renderer in PCSX2 before booting the US v1.10 disc. Start video capture just before selecting **Demo** on S-5 and stop it after the second cut. Preserve the capture profile and its session log with the recording. Use 640×448, 59.94 Hz and a lossless codec such as FFV1. On a KMS console with a 640×480 mode, GDB, Pillow, FFmpeg and ffprobe, run the x64 comparison below. It writes seven PNG pairs with PCSX2 on the left and the native field on the right. The road metric averages absolute channel differences on an 80×56 grid over rows 32 through 47, without shifting the images. The test allows a mean absolute road-band difference of 15/255 at each checkpoint. Two independent PCSX2 Software recordings measured maxima of 10.58 and 11.81 on the RX 9070 XT. The runner also keeps the raw reflection buffers and debugger trace. [Comparison runner](tools/verify_pcsx2_replay.py)

```sh
python3 tools/verify_pcsx2_replay.py /path/to/us-disc-install \
  "/path/to/PCSX2/videos/recording.mkv" --output /tmp/s5-retail-check
```

### 2026-12-02 — European PAL v1.00 on native x64

The European disc identifies itself as SCES-50294, version 1.00, with PAL video in `SYSTEM.CNF`. Its ISO SHA-1 is `6a603d8a7e7cd486c5c680fcfabc5a2c644ac1f2`. The installed Linux x64 game mounted the ISO on RADV, indexed 5,428 files in 57 folders, resolved 80 courses and reached lap 1 of a six-car Arcade race. A DVD CHD v5 made from the same ISO passed raw and overall SHA-1 verification and booted through the regular disc reader. English (UK), French, German, Italian and Spanish each selected the EU car databases and product configuration. The tests used private settings and saves.

| Check | PAL result |
| --- | --- |
| File layouts and realtime text | 262 files matched i686 at both addresses. The complete 34,641-byte MLTX file matched an independent relocation. T517 found all 194 keys and the checker validated all seven language blocks. The US repeat covered 260 files and 193 keys. |
| Sound and movies | The engine sweep, sequencer and two 60-second race-music trials matched sample for sample, including pause, resume and loop. The 640×512 opening produced 5,479 picture records and 9,558,528 stereo frames at 44.1 kHz. Two passes of the 320×112 menu background produced 600 records. All PAL display timestamps advanced by 40 ms and all seven sampled pictures matched. |
| Textures, palettes and fonts | All 2,858 named images in 23 packs and all 7,318 kanji cells matched. The UK Laguna Seca and Route 5 course palettes, nine bitmap faces and Latin and Japanese replacement fonts matched across all 21 framebuffer pairs. |
| Models | Six VIF assets exported identical geometry, materials and statistics. Five car files produced 45 matching Vulkan captures with zero validation errors or warnings. The PAL-only `cars/day/ma1111` changed 670 brake-lamp pixels. The animated US test car `la0008` is absent from this disc. |
| Wet-road S-5 | The raw PAL `demo/L0S0005_p` played from the CHD with zero loose-file overrides. Both builds matched before reflections, after reflections and after cars and effects at ticks 47, 301, 302 and 303. The director cut at tick 302. A separate x64 trace ran to the replay's normal return and saw no further director cut. The launcher normally installs a replacement for this replay, so reproducing the stock trace requires a marker-only data folder. |
| S-8 wheels, brakes and meters | On the raw PAL `demo/L0S0008_p`, all 44 generated wheel packets, nine dial packets, 60 wheel framebuffer pairs and seven HUD pairs matched i686. Captures followed the same recorded input frame across runs. The wheels had visible motion blur at ticks 180 and 245 and had nearly stopped by tick 420. Changing from the original 320 km/h scale to 200 mph changed 490 pixels. Switching back restored the original image. |

**Linux disc installation.** The first full `--install` extracted the game but left ten SQLite staging files with literal backslashes in their filenames. The launcher and the runtime now pass the host path to SQLite. A fresh installation wrote three regional parameter databases, one common database, five game configs and one realtime-text database. All ten passed SQLite's integrity check and the staging files were gone. The installed launcher then booted the extracted data into a six-car Arcade race. The game rebuilt 34,641 bytes of realtime text, read the EU parameter and product databases, and loaded the common colours and race modes. The Linux host test covers conversion and reopening in a Unicode directory on both architectures. [Launcher database conversion](src/launcher/databases.cpp) · [Runtime database reader](src/platform/sqlite_file.cpp) · [Linux regression test](tools/linux_host/main.cpp)

**Retail timing and framing.** PCSX2 2.8.2 booted the same ISO (ELF CRC `B590CE04`) with its software GS renderer. It reported 640×512 interlaced at 50 Hz. A 284-frame lossless capture was tagged 50/1 fps. The native game advanced 599–601 simulation ticks per 10 seconds in the settled Arcade race on a 60 Hz display. The retail first-boot language screen offered all five languages. The native game defaulted to English (UK) and accepted the other four through its language setting.

The English title screens placed the yellow Arcade Mode lettering at the same bounds (x 264–385 and y 312–331) after box-filtering the native 720×540 image to the reference's 640×512. The white copyright lettering differed by one pixel at the right edge. The moving background was excluded. The race-menu comparisons below cover four dry tests and wet S-5. The US S-5 vertical framing tolerance still needs independent validation on PAL.

The native launcher uses the disc serial to select data. Both regions enter the same compiled `gt3_main` and the scheduler uses a nominal vblank period of 1001/60000 seconds. For live driving the native dynamics code advances the running race clock by 50 thirds of a millisecond per update. Original PAL disc demonstrations now use 60 thirds per update, as described below. The equivalent instruction in the unpatched PAL executable adds 60 at EE address `0x001F0D30` (20 milliseconds). A 50 Hz display mode alone would leave those timing assumptions in place. Compare elapsed race time, car position and camera transitions at matching points on the retail recording before changing the simulation rate. [Linux entry point](src/main/linux_main.cpp) · [Scheduler](src/platform/scheduler.cpp) · [Race clock](src/game/race/dynamics/T308_race_progress.cpp)

**Race-menu Demo comparison, 2026-12-03.** The x64 KMS build at `af89e8b` and PCSX2 2.8.2's software GS played the PAL Smokey Mountain R-2 demonstration. PCSX2 started from a state at the license menu on the European disc. A debugger opened the same event on native. Both runs selected **Demo** with a controller or keyboard. The real-time measurements used the normal game clocks. PCSX2 recorded one lossless frame per 50 Hz field.

| Successive R-2 camera cuts | PCSX2 field interval | PCSX2 elapsed | Native with installed demos, 640×480/60 Hz |
| --- | ---: | ---: | ---: |
| First to second | 372–565 | 3.860 s | 3.854 s |
| Second to third | 565–704 | 2.780 s | 2.720 s |

Both recordings held a close-up of the Corolla after the third cut. The front wheel and headlight filled the PCSX2 view. The native shot showed the rear wheel and the door. Dust was visible around the native wheels as the car passed the Peugeot sign. From the first cut to the return of the menu, native took about 41.2 seconds and PCSX2 took 36.9 seconds. These endpoints use entry to the native menu routine and the first visible PCSX2 menu field. The launcher supplies its own R-2 input recording (8,064 bytes). The disc's plain and PAL-suffixed files are 8,576 and 8,000 bytes respectively. Supplying the PAL-suffixed file to the native menu in isolation changed the later shots and return time again. A single change to playback speed cannot account for those differences. [Launcher demo installation](src/launcher/install.cpp)

**Title-screen rally attract.** Letting the PAL title sit idle started the Subaru and Mitsubishi rally sequence on both systems. Both directors selected the camera facing the Citroën banner. At 0.4 and 2.0 seconds after the cut, both cars were visible in the PCSX2 software capture. Dark dust obscured both cars in the native capture. PCSX2 showed this shot in near-monochrome and returned to colour on the next shot. Native chose a colour treatment. The director randomizes colour and frame effects at cuts. [Replay camera effects](src/game/camera/T390_camera_mode1.cpp)

The game reuses one GS depth-buffer address for the 640×448 scene and a 64×64 effects buffer. When the dust pass copied the scene depth, Vulkan sampled the last-bound 64×64 buffer. Its depth was zero throughout, so dust behind either car could cover the body. Vulkan now uses the GS texture pitch and dimensions to find the matching depth buffer at that address. A GPU regression writes distinct depths to two buffers sharing an address and checks which one the texture copy reads. [Vulkan depth selection](src/engine/pgl/vulkan/targets.cpp) · [GPU regression](tools/vulkan/effects.cpp)

With the camera seed fixed and one simulation tick per draw, the old and corrected builds emitted byte-identical dust draw packets at all six checkpoints, 135–315 ticks after the first particle. In the corrected banner shot both cars remain visible as they approach, with dust trailing behind them, as in the PCSX2 software recording. A separate run from the PAL title screen exercised FSR Performance at 1920×1080 input and 3840×2160/120 Hz KMS output. The installed Smokey Mountain R-2 race-menu Demo also played through to the menu. Its first two camera-cut intervals were 3.852 and 2.720 seconds with the fix. A subsequent run measured 3.845 and 2.722 seconds against 3.860 and 2.780 seconds in the PAL PCSX2 Software recording.

On the US S-5 wet race, the first two cuts remained 361 NTSC fields apart in the existing PCSX2 recording. Selecting Demo on native at 3840×2160/120 Hz with 2× MSAA and full reflections put those cuts 6.026 seconds apart by the monotonic clock (6.023 seconds in PCSX2). An independent 640×480 fixed-tick run toggled replay depth of field. Turning it off changed the native post-effect field by 0.45–2.43 levels per 8-bit RGB channel across seven checkpoints. The matched PCSX2 images retained differences in both settings. [US replay comparison](tools/verify_pcsx2_replay.py)

To repeat the asset tests, extract `GT3.VOL` from SCES-50294 and register the disc with the launcher. The optional native disc, model, texture and S-8 diagnostics accept `--release pal-v1.00`. The texture and replay runners copy the install marker into a private folder so the recordings come from the disc. The automated S-5 acceptance test uses the US recording. [Disc and media](tools/verify_x64_disc.py) · [Models](tools/verify_x64_models.py) · [Textures](tools/verify_x64_textures.py) · [US retail S-5](tools/verify_pcsx2_replay.py) · [S-8](tools/verify_x64_wheels.py)

#### Four more PAL race-menu demonstrations

On 2026-12-03 the European disc (SCES-50294, CRC `B590CE04`) ran R-1, R-8, S-5 and S-8 through the license test's **Demo** menu. PCSX2 2.8.2 Software recorded 640×512 at 50 fields per second, 4:3, with automatic deinterlacing and game patches disabled. Disposable menu states supplied the prerequisite medals. The Linux x64 game used the launcher's installed demos, 640×480 at 60 Hz over KMS, 100% render scale, original reflection detail and normal game timing.

| Demonstration | PCSX2 fields at consecutive camera cuts, zero-based | Seconds between cuts in PCSX2 Software | Seconds between cuts on native |
| --- | --- | --- | --- |
| R-1, Tahiti Circuit test section, Peugeot 206 | 397 → 606 → 737 → 868 | 4.18, 2.62, 2.62 | 4.188, 2.619, 2.619 |
| R-8, Tahiti Maze, Lancer Evolution VII Rally Car Prototype | 244 → 341 → 548 → 721 | 1.94, 4.14, 3.46 | 1.933, 4.187, 3.487 |
| S-5, Special Stage Route 5 Wet, Sprinter Trueno | 345 → 645 → 793 → 1092 | 6.00, 2.96, 5.98 | 6.022, 2.920, 5.956 |
| S-8, Côte d’Azur, Toyota GT-One | 170 → 335 → 530 → 807 | 3.30, 3.90, 5.54 | 3.286, 3.988, 5.422 |

To repeat the timing check, begin PCSX2 video capture at the race menu and select **Demo**. Pair the outgoing and incoming views on both sides of each cut. Absolute field numbers depend on when capture starts. Divide the number of PAL fields between paired cuts by 50. On native, log the monotonic clock at the corresponding replay camera change (`F_0020EE50`), and confirm the change on the displayed KMS image. Here the reference recorded every field and the KMS capture sampled 15 displayed frames per second. Native intervals in the table come from the clock trace.

The following timings run from the first pictured cut listed for each demo to the first frame showing the race-menu icons on return. The native capture resolves this endpoint to about 0.07 seconds.

| Cut to visible menu | PCSX2 Software | Native with installed demo |
| --- | ---: | ---: |
| R-1 | 20.72 s | 23.0 s |
| R-8 | 132.56 s | 132.7 s |
| S-5 | 126.12 s | 131.4 s |
| S-8 | 99.28 s | 105.0 s |

**R-1 replay input.** The installed demo reaches the same early dirt corner as the reference. PCSX2 then holds the Peugeot in that corner until the menu returns. The installed native demo drives on through two further camera cuts. Replacing only the native demo input in a private data folder with the PAL disc's `demo/L0R0001_p` makes the car stop earlier, beside the paved straight. The installed file is 8,320 bytes and the PAL input is 7,040 bytes. With that file the port returns to the menu 15.7 seconds after the same cut. The substitution changes where the car stops and still misses the retail line. [Demo loading](src/game/menu/race_menu/T102_race_menu_helpers.cpp)

**R-8 dust.** Both versions keep the Lancer's body visible and put a light brown plume behind it on entry to the first dirt hairpin. Their paths then diverge. The long stationary shot looks at the rear of the Lancer in PCSX2 and at its front in the port. The rear of the car is briefly obscured by settling dust in the software reference.

**S-5 wet road.** The Trueno, the red columns, the tunnel and the following Dunlop wall appear in the same sequence. The directors still reach corresponding trackside shots about a minute in. Later the reference holds a view down the wet road beside the outer wall. Native continues through a close shot of the roof, then holds the car in view at a different corner.

**S-8 sunlight.** In the uphill Côte d’Azur shot, the native glare initially left the road too dark. A graphics dump from the original PAL game in PCSX2 Software shows the work texel cleared to red 255. The visibility reduction writes its alpha. The final store uses a textured sprite with vertex red 63. The GS first modulates red (`255 × 63 >> 7 = 125`), then blends with the unobstructed alpha (`125 × 255 >> 7 = 249`). The retail sun draw uses vertex alpha 249. The native shader previously skipped the texture modulation and emitted 125. Both native shader paths now perform the two integer operations. The Vulkan fixture checks full, partial, zero and saturated results. [Flare shader](src/engine/pgl/native/shaders/pgl.hlsl) · [GPU regression](tools/vulkan/effects.cpp)

With one simulation tick per draw, the native scene's RGB was byte-identical before the sun draw at replay ticks 798 and 827 across the old and corrected shaders. The sun visibility texel's red changed from 125 to 249 at both ticks. In normal playback, the installed x64 Vulkan game was compared with the same PAL 50 Hz software recording. The table gives mean RGB in the road patch at x 280–489 and y 385–444 after resizing both displayed images to 640×480. Times are relative to the cut away from the sun (PCSX2 field 807). The samples include small differences in replay tracking and display timing.

| Before cut | PCSX2 Software | Native before | Native corrected |
| --- | --- | --- | --- |
| 0.6 s | 179, 165, 111 | 139, 132, 96 | 179, 163, 110 |
| 0.4 s | 178, 164, 111 | 143, 137, 101 | 182, 166, 114 |
| 0.3 s | 176, 162, 110 | 143, 137, 102 | 179, 164, 113 |

The later S-8 replay path still diverges. PCSX2 shows the Toyota close to a barrier while the native camera holds a wider rear view.

#### PAL B-1 driving, Laguna Seca and Route 11

On 2026-12-03 the European disc (SCES-50294, CRC `B590CE04`) ran in PCSX2 2.8.2 Software at 640×512, 50 fields/s, automatic deinterlacing and 4:3, with game patches disabled. The installed Linux x64 Vulkan build used direct KMS at 640×480/60 Hz, original aspect and 100% render scale. B-1 used **Start** with a virtual controller on each system. S-6 and S-7 used the license menu's **Demo** and the launcher's installed recordings unless specified.

**B-1, Test Course.** Hold full throttle from the start in the automatic New Beetle 2.0. Leave steering and brake untouched and drive through the marked stopping zone. At 143 km/h after impact, the PAL disc in PCSX2 Software shows one cone ahead of the bumper. The US v1.10 disc (PBPX-95503) in the same software renderer shows two at 89 mph. Linux with PAL assets and its 60 Hz simulation also shows two. The PAL and native results repeated on a second run.

Both cars touch the inner cone at X = −972.1 m and the outer cone at X = −973.3 m. In the PAL EE trace the inner cone gained 36.8 m/s forward on the first contact. The outer cone moved 0.296 m sideways and stayed at the row. The corrected native car first sampled the cones at longitudinal position 592.7583 m, where its bumper launches both forward. PAL sampled them at 592.2280 m. Supplying that longitudinal position to the native collision code for one update reproduced the sideways deflection. The 50 Hz game and the 60 Hz game reach the row at different points in a physics step. [Loose-object collisions](src/game/car/physics/T167_rigid_body.cpp) · [Race clock](src/game/race/dynamics/T308_race_progress.cpp)

| B-1 HUD reading, first run | PAL PCSX2 Software | Linux x64 before the physics fix |
| --- | ---: | ---: |
| Speed at 10 s | 90 km/h at 10.000 | 90 km/h at 10.016 |
| First split (T1) | 18.434 s | 18.402 s |
| Speed at 20 s | 128 km/h at 20.000 | 128 km/h at 20.016 |
| Speed at 30 s | 152 km/h at 30.000 | 153 km/h at 30.000 |

Between the 10 s and 30 s readings, the reference advanced 1,000 PAL fields and the native KMS capture advanced 600 samples at 30 samples/s. The close acceleration and clock readings make B-1 a useful control for the larger replay differences.

**B-1, pedals released.** Choose Try Again and leave the Beetle at the line. Five PAL PCSX2 state captures at race times 1.420, 5.420, 10.420, 15.420 and 20.420 s gave the same longitudinal position, 1619.575195 m. The original native build drifted 7.32 cm over just the ten seconds between simulation ticks 660 and 1260. The corrected car holds the reference position through the first 20 seconds while velocity builds. The car eventually moves on both systems. [Car state layout](include/game/sound/T288_car_sound.h)

The EE scalar adder retains one guard bit when aligning operands. Host round-toward-zero arithmetic alone moved the car by one representable float even when its displacement was less than half that size. Grid heading, starting position and both full and partial collision-box steps now use the EE alignment. The B-1 grid has a heading offset of about −1.22 × 10⁻¹⁶ rad. Adding it to π now gives the retail heading of 3.141592741 rad and places the car at the measured X of −972.500244 m. A regression covers the actual grid-heading calculation and both collision-box paths. [EE scalar addition](src/engine/pdistd/ee_float.h) · [PCSX2 2.8.2 implementation](https://github.com/PCSX2/pcsx2/blob/v2.8.2/pcsx2/x86/iFPU.cpp#L366-L445) · [Car pose regression](tools/linux_host/car_box_pose_test.cpp)

**S-6, Laguna Seca.** Both cameras pan across the Bosch board into the sun. In the retail pan the Viper fills much more of the picture and the glare reaches the top edge. Native keeps more of the car and sky in view. The camera framing prevents an opacity comparison for this shot. The retail camera subsequently holds on the Firestone bridge. The installed native demo passes the bridge and holds a rear view of the Viper by the Bridgestone wall.

**S-7, Special Stage Route 11.** Both versions open on the TVR's headlights beneath the start lights. PCSX2 later holds on the car at the black-and-yellow barrier under the Nissan sign. The installed native demo carries on through additional camera cuts. Replacing only the installed `L0S0007` (14,336 bytes) with the disc's `demo/L0S0007_p` (12,928 bytes) in a private install makes the native TVR stop much earlier alongside the orange-lit wall. At 34 s after the first cut away from the starting straight, all three recordings show different locations. Supplying the PAL input alone did not reproduce the retail route. [Demo loading](src/game/menu/race_menu/T102_race_menu_helpers.cpp)

**PAL disc demo playback, 2026-12-03.** The European menu now reads the disc's regional input, including the UK variant when present. Recorded input, car physics and the running race clock advance together at 50 Hz. The foreground can still draw at the display rate. The 60 Hz menu steps its background preview separately. At partial pedal pressure these recordings use the retail curve. In S-7, a brake input of 880/4096 produced 0.293359 on the PS2 and on corrected native. The previous response was 0.214844. [Regional demo selection](src/game/app/pc_pal_demo.cpp) · [Replay clock](src/game/app/pc_frame.cpp) · [Pedal response](src/game/car/physics/T342_car_input.cpp)

The PAL reference was captured from the European disc in PCSX2 Software. The native baseline used the same PAL input file in the earlier 60 Hz build. The corrected run used the normal **Demo** menu with a previously prepared image folder. Recorded steering, throttle and brake matched at every common sample in the first 17 seconds. The table gives the 3D distance between the TVR and its PCSX2 position after the same recorded input.

| S-7 input sample | Time in PAL recording | Earlier 60 Hz build | First 50 Hz build |
| ---: | ---: | ---: | ---: |
| 100 | 2 s | 11.50 m | 0.0001 m |
| 600 | 12 s | 118.54 m | 0.0042 m |
| 850 | 17 s | 191.12 m | 0.0144 m |
| 1000 | 20 s | 211.06 m | 0.50 m |
| 1200 | 24 s | 278.12 m | 78.69 m |

The first S-7 regression checked both 20 ms intervals, pad values, applied brake and position through sample 850. A fresh full extraction and the existing mounted ISO gave the same four checkpoint errors. At sample 1100 native raised the license collision fault with an impact value of 0.32766. On the next sample it applied full brake while PCSX2 still applied full throttle and zero brake. Late in R-1, PCSX2 held the Peugeot in the dirt corner while corrected native continued through the turn. Live B-1 still uses the native 60 Hz simulation. Its first cone contacts repeated at longitudinal position 592.7583 m. [S-7 regression](tools/verify_pal_demo.py)

The course titles on both demos use capital letters throughout in PCSX2 and mixed case in the native game. The replay watermark is dimmer on native. In the corresponding S-7 rear view, the interior of the logo's second white bar averaged RGB (143, 143, 143) on PCSX2 and (94, 93, 94) on native. The sample used x 514–523, y 413–417 on the 640×480 display image. Both differences have explicit enhanced-HUD code paths. The title preserves the course name's case and the logo uses half-grey additive blending. [Course title](src/game/race/display/T154_race_display.cpp) · [Watermark](src/game/race/display/T157_race_display_parts.cpp)

### PAL demo trajectory regression

The European disc (SCES-50294, CRC `B590CE04`) stores controller inputs for these demonstrations. We selected **Demo** in the license menu in PCSX2 2.8.2 Software and measured the car after each recorded input at 50 Hz. The menu background preview diverges after a license failure, so the reference uses the foreground demonstration. Two full emulator runs per demo gave identical binary32 X, Y, Z and heading words throughout. A third asynchronous R-1 capture read frame 245's pose under both 244 and 245. The other two captures agreed at both frames. The native runs matched both reference trajectories on every frame. The regression hashes the four words in that order and checks collision, automatic braking and driver control separately. [Native regression](tools/verify_pal_demo.py)

| Foreground demo | Inputs compared | Collision fault | Following tick | Result |
| --- | ---: | --- | --- | --- |
| S-7, TVR Griffith at Special Stage Route 11 | 7,011 of 7,011 | 1,318 (26.36 s) | Full brake at 1,319 | Stops against the black-and-yellow barrier |
| R-1, Peugeot 206 at Tahiti Circuit | 1,293 of 1,293 | 801 (16.02 s) | Full brake at 802 | Enters the stopped state at 913 (18.26 s) |

In S-7 the previous build was 7 mm off line at the kerb around input 810. The tyre loads changed and the steering reached its limit one tick early. Native then struck the barrier at input 1,100 and was 78.69 m from the reference by input 1,200. The disc simulation now uses the EE scalar adder's guard bit and the reference rounding for division and square root in the drivetrain, suspension and road-height interpolation. [Replay arithmetic](src/engine/pdistd/replay_arithmetic.cpp) · [PCSX2 2.8.2 EE arithmetic](https://github.com/PCSX2/pcsx2/blob/v2.8.2/pcsx2/x86/iFPU.cpp)

In R-1 the Peugeot's track width rounded to 1.529999852 m on native and 1.529999971 m in the original game. Restoring the original software double-to-float rounding aligned the car through impact. The wall solver also uses a reciprocal-square-root instruction with its own rounding, and the clutch lock lasts ten PAL ticks. These changes reproduce the slide and downshift after the crash. [Car setup](src/game/car/physics/T284_car_param.cpp) · [Wall solver](src/game/car/physics/T376_car_box_walls.cpp) · [Clutch](src/game/car/physics/T296_car_drivetrain.cpp)

### PAL sector-time car icons on Linux Vulkan

A paused PAL Arcade race showed opaque blocks around the car next to the sector-time difference. In the 64×32 generated icons, the model colour and the intermediate silhouette were intact. The alpha-only downsample read the RGB owner of a shared PSMCT32 block. Vulkan now looks up the high-byte owner for this draw. Captures from the same six-car Arcade route showed clean silhouettes on all six icons. A GPU fixture samples alpha from a framebuffer that shares its address with an RGB upload, and checks that the destination colour survives. [Framebuffer ownership](src/engine/pgl/vulkan/ownership.cpp) · [Vulkan pixel check](tools/vulkan/effects.cpp)

### Full replay loop on Linux x64

The European SCES-50294 and US PBPX-95503 v1.10 discs contain 125 distinct replay files. Of those, 120 play in the original game. Five use older serializers. Selecting them in the original Replay Theatre left the game in the gallery and started no input recorder. The launcher supplies a further 54 distinct recordings. Several filenames occur on both discs or in the installed overrides, so the inventory identifies recordings by SHA-256.

The native Vulkan runs used direct KMS. The comparison used PCSX2 2.8.2 Software, the foreground **Demo** action or Replay Theatre, and the same recording bytes. Both players were measured in each split-screen race. European S-1 has different recordings in English and French, so each comparison used the corresponding language. For the launcher's replacements, a private copy of the US image supplied those inputs to the original game. Each sample contains the binary32 X, Y, Z and heading at one recorded input.

All 174 playable recordings returned at the same input on both systems. Of the 583,736 shared samples, 583,688 matched all four words at the same input and 48 matched the immediately adjacent input during asynchronous emulator sampling. The comparison found no other differences. In 144 recordings the game consumed the entire file. The remaining 30 are Time Trials that disqualify the driver before the stored inputs end. The extra native runs let the recorder continue past the result screen and checked the common prefix against the normal run. PCSX2's gameplay reference ends when the original game returns to its menu.

| Recording source | Playable recordings | Stored player inputs exercised on native | Player inputs before normal return | Poses sampled on both |
| --- | ---: | ---: | ---: | ---: |
| PAL and US discs | 120 | 496,071 | 397,176 | 397,066 |
| Launcher replacements | 54 | 244,131 | 186,794 | 186,670 |
| Total | 174 | 740,202 | 583,970 | 583,736 |

US A-1 drifted from input 51 when the port selected host arithmetic and pedal response. PAL S-8 exposed a steering value shared by the HUD and the low-speed collision solver. Time Trial 1 also exposed a regional timing error in the disqualification fade. The PAL disc recording now returns to the menu at input 2,337 and the launcher's 60 Hz version returns at 1,476, matching the original game in each case. [Replay regressions](tools/verify_disc_replay.py)

The launcher's B-4 is the sole recording in the set with a saved car-tuning table. Its player grip is 100%, but converting that percentage by multiplying by `0.01f` under round-toward-zero reduced all four tyre grips by one representable float at the first input. The car's position started to drift at input 290. Applying 100% as exactly `1.0f` reproduced the reference trajectory through input 2,811. [Car multipliers](src/game/app/pc_car_tuning.cpp)

Three bundled filenames specify International A while their stored event codes identify A-4, A-5 and A-7. A new install preserves the disc's corresponding IA files. On an existing image-backed install, the **Demo** menu reads the original IA recording from the image. Through the real US menu, IA-4, IA-5 and IA-7 matched PCSX2 and ended at inputs 2,820, 2,445 and 3,506 respectively. Opening a bundled file directly still uses its embedded A-license event. [Race menu](src/game/menu/race_menu/T102_race_menu_helpers.cpp) · [Installer](src/launcher/install.cpp)

The PAL and US title screens each have ten further events driven by live AI. With the S licence unlocked, the native build and PCSX2 advanced through all ten in the configured order on each disc and returned to Seattle. The native runs recorded the normal time-limit result for every event. The comparison used independent replay cameras.
