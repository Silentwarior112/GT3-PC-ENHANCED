# Linux replay performance handoff

The installed PAL launcher (`opentourist3-pal`) runs the optimized x86-64 Vulkan build. The v0.1.2 Linux x86-64 AppImage includes these renderer changes. The measurements below use the PAL disc on a Ryzen 7 9800X3D and Radeon RX 9070 XT, with a 3840×2160, 120 Hz KMS output.

## Native 4K follow-up, 2026-12-06

These two renderer changes are newer than the v0.1.2 AppImage and are on the `native-4k-performance` branch. They were measured at 3840×2160 with FSR off.

**Render-pass restarts.** The cost at 4K was the number of render-pass restarts per frame, which fell from 150–1,640 to 47–119. With the driver's defaults all eleven replays averaged 118.3 to 120.0 fps against the 120 fps cap, from 84.4 to 120.0, and the slowest 100-tick window was 110.0 fps, from 72.1. The final picture matched the previous build byte for byte at 78 fixed ticks across 13 replays with `RADV_DEBUG=nohiz`. [Causes, table and verification](x64_port.md#native-4k-without-upscaling)

**Hierarchical Z.** With Mesa 26.3.1's hierarchical Z on this GPU, 16-pixel blocks change between runs of the same frame in Tokyo and Tahiti Maze. The build before these changes does it too. The game now adds `nohiz` to `RADV_DEBUG` on RDNA 4 with RADV and logs that it did. `GT3PC_RADV_HIZ=native` keeps the driver's default. Builds before that commit still need `RADV_DEBUG=nohiz` in the environment for byte comparisons. The switch costs 0.2 to 3.7% GPU time over a replay and 6.3% in the heaviest shot. The replays now average 116.3 to 120.0 fps.

The heaviest Seattle Circuit shot (ticks 700–899) runs at 107 to 110 fps with hierarchical Z off and 108 to 115 fps with it on. It issues about 6,400 model batches, and both GPU and CPU time are near 8 ms a frame.

The scripts and captures are under `build/perf-4k/`. `bench.py` measures a replay, `parity4k.py` captures fixed ticks, and `verify_all.sh` and `verify_hiz.sh` repeat the two checks. The verified executable has SHA-256 `6c56c92c7bf6b930f826fa1698a5f7d1e1b6dcd02b697f1521510b721f5dd622` and is not installed.

## What changed

- The slow Seattle shot spent most of its GPU time in the 3D scene. Restricting framebuffer copies to the screen area a model can touch reduced the average copied area from 770 million to 44 million pixels per frame. Uncertain projections retain the full copy. The raster scissor and clipping shaders still draw the original geometry.
- Reusing descriptors brought updates from 5,720 to 633 per frame in that shot. Tighter Vulkan barriers and skipping an unused CPU flare download let the CPU and GPU overlap more work. The flare query and the draws that consume it still use the same GPU result strip.
- Overlapping textures now share hashes of unchanged GS blocks. Wet replay camera cuts also revealed that short-lived textures were evicting materials immediately before their next use. The new eviction order keeps the existing 128 MiB and 2,048-entry limits.
- The Grand Valley camera cut near tick 282 spent 5.0 ms decoding 40 indexed textures. Resolving the address once per block row and expanding the palette once per texture brought the worst nearby frame from 20.41 to 14.50 ms.

The slow Seattle shot improved from 39.6 to 89.0 FPS and the wet replay from 83.8 to 109.4 FPS with FSR Performance. The six-car Midfield stress case improved from 55.7 to 92.1 FPS with FSR Quality and 300% draw distance. The ten PAL attract entries had four frames over 16.67 ms in 22,732 measured frames. The longest was 17.39 ms. Grand Valley’s later shot near tick 1165 had two late frames and reproduced across runs. [Timing windows, percentiles, and settings](x64_port.md#replay-frame-times-on-4k-kms)

## Verification and reproduction

All 24 game CTest cases passed, including nine retail-reference regressions. The separate texture decoder regression also passed under AddressSanitizer and UBSan. Four physical KMS Vulkan checks passed with zero validation errors or warnings. The new mirrored model fixture checks destination alpha. Fixed-tick comparisons cover final pictures, FSR scene color, depth, motion vectors and the S-8 sun visibility strip. All 51 captures matched the previous renderer byte for byte on the installed build. They include 11 S-5 and Seattle screenshots, 36 FSR inputs across those scenes, two S-8 screenshots and two readbacks of the sun visibility strip.

```sh
cmake --preset linux-x64-game
cmake --build --preset linux-x64-game
ctest --test-dir build/linux-x64-game --output-on-failure
cmake --preset linux-x64
cmake --build build/linux-x64 --target texdump
ctest --test-dir build/linux-x64 -R texture_decoder --output-on-failure
```

The local evidence is under `build/replay-performance/`. Each benchmark directory contains frame times, sampled GPU counters, settings, and a game log. From this checkout on a free KMS console, the following commands repeat two cases with the saved PAL settings and isolated benchmark saves. Each run uses a different output directory. The measurements include simulated audio with dummy output. The [retail replay regression instructions](README.md#retail-replay-regression) describe how to set up the PCSX2 comparison fixtures on another machine.

```sh
python build/replay-performance/measure.py handoff-seattle attract0 installed
python build/replay-performance/measure.py handoff-wet attract3 installed
```

For the remaining Grand Valley dip, the local run directories are `gv2-repeat` (Vulkan call timings), `indexed-gv2-natural` (real-time repeat) and `final-slot-8` (installed build). Graphics utilization reached 100% in the sampled section. The last verified executable has SHA-256 `4797f709bc975e831a09147a5154e8b7555bd1996746fa9edc7fc48446d1de42`.

The pre-install executable is at `build/replay-performance/preinstall-gt3pc_vk`. The installed candidate is `~/.local/bin/gt3pc_vk`. Hardware timing coverage is limited to this machine. The 120 Hz display exposes headroom above 60 FPS, and some camera angles still fall short of 120 FPS.
