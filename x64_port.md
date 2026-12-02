# Native x64 port tracker

The `linux-x64-game` preset builds the full Linux Vulkan game as an x86-64 process. The US v1.10 disc boots, the Arcade menus accept keyboard input, and a six-car race runs with player input and native rendering. The `linux` preset provides the i686 comparison build. The `linux-x64` preset provides asset tools and component tests. The roadmap also calls for a native libretro core. [Project roadmap](ROADMAP.md)

## Standalone x64 game

Build the native Linux executable with Clang and run it from a KMS/DRM console.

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
| Linux build and dependencies | Verified for standalone Vulkan | LP64 Clang links the full game with native Vulkan, SDL3, libchdr, SQLite and FFmpeg. All eight tests pass in each of the standalone x64, i686 and x64 component build directories. | Repeat on a second Linux installation. |
| File addresses and fixed layouts | Partial | The game’s outer car header stays 24 bytes and survives copying. Bounded readers resolve the body, GTCI axle records, embedded tire and wheel, GTM1 tables, and the GTBR brake file. Tests cover distinct saved bases, backward references, subfile bounds and host addresses above 4 GiB. | Inventory the remaining relocation sites by file type. Keep disk and save sizes explicit as host objects acquire native pointers. |
| VIF model inspection | Verified for sampled formats | `mdldump` traverses GTM1, wheel, car, course, sprite and bare VIF data without rewriting the file. Real-data comparisons are recorded below. | Add other regions and runtime-generated model packets to the comparisons. |
| Game model loading and drawing | Partial | Six disc cars draw a body plus front and rear wheel assemblies on x64. Changing wheel spin changes both wheels independently of the body. Reloads and captures match i686. | Connect the mutable ModelSet interpreter and its material, reflection and animation state to a live car draw. |
| Generated tire, brake and meter packets | Partial | T448 emits movable VIF packets. T462 tread, faces and shadow geometry and T449 disc and caliper packets and poses match the i686 game. Vulkan executes the tread callback’s wrap state and draws textured brakes from queued pose snapshots. | Integrate drivetrain tire profiles and wheel clearance, then compare shadows, brake glow, blur and distance levels in a race. Port the meter packet callers. |
| Textures, palettes and fonts | Partial | Live menus, car and track textures, font alignment and animated Tex1 palette records work on the tested Arcade and rally demo routes. Fixtures also cover reloads and wheel-face texture selection. | Check paint changes, additional animated palettes and fonts from other regions. |
| Vulkan rendering and KMS presentation | Verified in an Arcade race | Live 3840×2160 KMS captures show the track, rival cars, rear-view mirror, minimap, rank and instruments on RADV. | Check more courses, weather, split-screen and replay views. |
| EE scheduling | Verified through race startup and driving | Loader, pad, audio, render and physics workers ran together. The Linux scheduler suite passes with the x64 game stack allocator. | Repeat race changes and exercise memory pressure. |
| Heap, startup and runtime ABI | Verified on the tested route | A 768 MiB low-address arena, guarded game-thread stacks, fixed-size disc records and native callback arguments support a playable race. | Audit remaining pointer casts in less-used game modes and save paths. |
| Disc, volume and databases | Partial | The standalone game mounted PBPX-95503 v1.10, enumerated 5,333 disc files, initialized English text and listed 80 courses. | Verify CHD and another release. |
| Menus and input | Verified for Arcade selection and driving | Keyboard Start skipped the intro. Confirm selected an Arcade race, and repeated accelerator input moved the player car from the grid. | Verify controller and steering-wheel input, GT Mode and returning from a finished event. |
| Simulation and race state | Verified in a six-car race | The local player (input ID 256) accelerated from rest past 30 m/s, crossed the start line and moved from sixth to fifth. | Compare fixed-tick trajectories with i686 and complete a multi-lap event. |
| Sound and movies | Partial | The native port loads INST and ENGN assets for the race, opens SDL audio and decodes the opening and menu movies. | Compare decoded PCM and playback timing against i686. |
| Saves and replays | Open for interchange | The rally attract demonstration runs on x64. A user-recorded replay and a save round trip still need verification. | Load an existing i686 save and replay, write disposable copies on x64, then reopen them on i686. |
| Standalone game and libretro | Standalone verified in Arcade | The full ELF64 Vulkan game opens the mounted disc, accepts input, drives and exits normally after bounded runs. | Verify additional modes, then port and exercise the core lifecycle. |

## Next game checks

1. Complete an event, return to the menus and enter another race in the same process. Check save and replay interoperability in both directions with i686.
2. Compare wheel and car rendering across camera angles and detail levels, including shadow, brake glow and paint variants.
3. Repeat the standalone tests with another supported disc, a physical controller and a second GPU.

## Using PCSX2 as a reference

PCSX2’s DMA code reads a PS2 address word, selects main RAM or scratchpad and returns a host pointer. For GT3’s native data, the corresponding boundary is the owning allocation. File records use their saved bases, and generated VIF parts use offsets from the start of each packet. Those offsets still resolve when the complete packet moves. [PCSX2 DMA address translation](https://github.com/PCSX2/pcsx2/blob/3428caf4004baaba2563d28d4e48b17d87877d3a/pcsx2/Dmac.cpp#L149-L175) · [GT3 generated packet writer](src/game/car/model/T448_strip_builder.cpp)

The PCSX2 scalar VIF unpacker also provides an independent check on which lanes an UNPACK writes or preserves. The strip and wheel fixtures exercise scalar strip lengths, three-component positions and normals, masked two-component texture coordinates, and unsigned four-component colors. The verification history records the comparison. [PCSX2 scalar VIF unpacker](https://github.com/PCSX2/pcsx2/blob/3428caf4004baaba2563d28d4e48b17d87877d3a/pcsx2/Vif_Unpack.cpp#L22-L96)

## Reproduce the component checks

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
for target in linux linux-x64; do
    build/$target/bin/vulkan_test --cars "$A" "$B" --brakes "$BRAKES" --output "/tmp/gt3-$target-am.ppm" || exit 1
    build/$target/bin/vulkan_test --cars "$B" "$A" --brakes "$BRAKES" --output "/tmp/gt3-$target-lo.ppm" || exit 1
done
cmp /tmp/gt3-linux-am.ppm /tmp/gt3-linux-x64-am.ppm
cmp /tmp/gt3-linux-lo.ppm /tmp/gt3-linux-x64-lo.ppm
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
- Both Linux presets pass seven CTests, including the generated packet, car bounds and command lifetime checks. The x64 strip and asset tests also pass under AddressSanitizer and UndefinedBehaviorSanitizer.

### 2026-12-02 — generated tires and posed brakes

- The unchanged i686 game at `f9951b0` supplied the packet and position reference. Four tire configurations covered ordinary and F1 geometry, mirrored UVs, bevels, inner faces, shadows and 8-, 12- and 18-segment circles. Two brake orientations covered the disc and caliper at nonzero spin, caliper angle and clearance adjustment. The x64 output matched all 21,344 reference bytes. Both builds use the game’s original single-precision sine and cosine routine for tire and brake rotations. The CPU regression checks those fingerprints, decodes the packets and verifies the recorded poses after overwriting the source and copying the command list.
- The rebuilt i686 game also ran `RaceTireModel::build` on the relocated `am0006`, `lo0024`, `li0002` and `cs0003` car files with the disc’s GTBR brake file. Across the three race detail levels, all 42 packets matched the previous game executable after normalizing part addresses. The comparison covered 58,240 bytes. Both executables continued through startup and exited normally.
- An independent x64 harness passed those 42 race models through the scalar UNPACK functions from the pinned PCSX2 source. Across 72 VIF blocks, all 2,130 vertices matched the native decoder for position, normals or colors, and textured UVs. GIF primitive settings and strip lengths also matched. The brake quads used captured i686 XYZ inputs. [PCSX2 scalar VIF unpacker](https://github.com/PCSX2/pcsx2/blob/3428caf4004baaba2563d28d4e48b17d87877d3a/pcsx2/Vif_Unpack.cpp#L22-L96)
- At 1920×1080 on the same RADV GPU, x64 and i686 produced byte-identical captures of six US v1.10 cars with zero Vulkan validation errors and warnings. The samples were `am0006`, `ho0022`, `lo0024` (F1), `li0002` (mirrored, separate axle models), `cs0003` (rear disc without a caliper) and `ho0068` (side-selected wheel variation). The previously relocated copies of `am0006` and `ho0022` also matched their originals on x64.
- Enabling brakes on `am0006` changed 22,977 pixels in the front wheel view and 21,626 in the rear, while the body view matched exactly. Both axle views also changed on `li0002` and `cs0003`. Each fixture run checks the stationary and rotating poses separately so a cached wheel image cannot pass the spin check.
- Both Linux presets pass eight CTests. The x64 geometry and asset bounds checks pass under AddressSanitizer and UndefinedBehaviorSanitizer. [Wheel geometry regression](tools/vulkan/wheel_geometry_test.cpp) · [Native car fixture](tools/vulkan/car.cpp)

For each subsequent port, update the affected row and append the build, content or fixture, and observed comparison to the verification history.


### 2026-12-02 — standalone game and Arcade driving

- Built `gt3pc_vk` as ELF64 x86-64 with the Linux x86-64 dynamic loader. The test host used Clang 23, an AMD Radeon RX 9070 XT, RADV and a KMS console. The mounted US PBPX-95503 v1.10 image supplied 5,333 files. Tests used separate save and settings directories.
- A bounded 75-second run accepted Start and Confirm, traversed the Arcade menus and ran a six-car, two-lap race. A 3840×2160 capture showed the player on lap one and the game exited normally.
- In a subsequent race, the driver’s accelerator input moved the local player from rest. At one sample the player reached 31.846 m/s and 322.335 m along the lap. The digital speed, gear, tachometer and speedometer rendered in their expected locations after checking them against the i686 HUD. The timer, mirror, minimap and rival cars were visible.
- The final executable also ran directly from the console for 62 seconds, navigated into Arcade, captured the race and exited with status zero.
- Leaving the title idle started a rally attract demonstration. After correcting the on-disc palette channel and key sizes, the game completed a 130-second run with moving cars, dust, trackside cameras and clean shutdown.
- The `linux-x64-game`, `linux` and `linux-x64` test suites each passed eight tests. The standalone test suite exercises both native Linux host services and the scheduler with guarded low-address game stacks.

To repeat a bounded Arcade run on this release, add `--run-for 75 --capture-on-exit` to the launch command. Press Enter to skip the opening, then Z to confirm the Arcade selections and accelerate once the race starts. Screenshots are written under `$XDG_DATA_HOME/gt3pc/screenshots` (normally `~/.local/share/gt3pc/screenshots`).
