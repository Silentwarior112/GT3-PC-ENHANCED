# Native x64 port tracker

The playable reference is the Linux i686 build of `gt3pc_vk`. The `linux-x64` preset currently builds the direct Vulkan renderer, the game’s tire and brake geometry, model and texture tools, and scheduler tests as native x86-64 binaries. Booting the game, driving a race, and playing a replay on x64 are open milestones. The eventual delivery target includes a native libretro core. [Project roadmap](ROADMAP.md)

## Subsystem status

“Verified” applies to the operation in the evidence column. “Partial” means an x64 implementation runs but still has an open game-facing dependency. “Open” means this tracker has no x64 acceptance result for that subsystem.

| Subsystem | Status | Current evidence | Next acceptance check |
| --- | --- | --- | --- |
| Linux build and dependencies | Partial | Separate x64 build directory, KMS-only SDL3, native Vulkan loader and SPIR-V shaders. The `linux` preset builds both i686 game executables. | Build the remaining platform libraries for x64, especially FFmpeg, then link the standalone game with the direct Vulkan backend. |
| File addresses and fixed layouts | Partial | The game’s outer car header stays 24 bytes and survives copying. Bounded readers resolve the body, GTCI axle records, embedded tire and wheel, GTM1 tables, and the GTBR brake file. Tests cover distinct saved bases, backward references, subfile bounds and host addresses above 4 GiB. | Inventory the remaining relocation sites by file type. Keep disk and save sizes explicit as host objects acquire native pointers. |
| VIF model inspection | Verified for sampled formats | `mdldump` traverses GTM1, wheel, car, course, sprite and bare VIF data without rewriting the file. Real-data comparisons are recorded below. | Add other regions and runtime-generated model packets to the comparisons. |
| Game model loading and drawing | Partial | Six disc cars draw a body plus front and rear wheel assemblies on x64. Changing wheel spin changes both wheels independently of the body. Reloads and captures match i686. | Connect the mutable ModelSet interpreter and its material, reflection and animation state to a live car draw. |
| Generated tire, brake and meter packets | Partial | T448 emits movable VIF packets. T462 tread, faces and shadow geometry and T449 disc and caliper packets and poses match the i686 game. Vulkan executes the tread callback’s wrap state and draws textured brakes from queued pose snapshots. | Integrate drivetrain tire profiles and wheel clearance, then compare shadows, brake glow, blur and distance levels in a race. Port the meter packet callers. |
| Textures, palettes and fonts | Partial | File-backed Tex1 decoding and command recording run on x64. A recorded upload retains the original transfer table. The reload fixture draws body, tread, brake and external wheel-face textures. It selects the full-detail face for each axle and the wheel’s palette variation. | Port VRAM relinking, font and image-pack loading, and CLUT animation. Exercise a menu and a car paint change. |
| Vulkan rendering and KMS presentation | Partial | GS commands, VU1 models, effects and game-shader fixtures render and read back on x64. | Connect the game-facing frame loop, readback callbacks and host images. Compare live menu, race and replay captures. |
| EE scheduling | Verified in isolation | `schedtest` runs the game's Linux scheduler and EE kernel adapter on x64, including priorities, wakeups, semaphores, vblank and delay timing. | Exercise loader, audio and render threads together during boot, then test shutdown and a second load. |
| Heap, startup and runtime ABI | Open | The full game still uses the 32-bit build guard and layout assertions. | Audit arena links, pointer-to-integer conversions, static initialization and callback arguments. Run startup with ordinary x64 allocations. |
| Disc, volume and databases | Open | The playable reference reads ISO/CHD and extracted data. | Mount content in an x64 host, resolve paths through the game's volume reader, and compare asset bytes and regional database records. |
| Menus and input | Open | The UI uses relocated layouts, images and fonts. | Reach the title and car selection screens, navigate by controller, and select and load a course. |
| Simulation and race state | Open | Vehicle and race code are outside the x64 build. | Compare a fixed-input race with i686 at the same region and tick rate. Check car state, timing and replay synchronization. |
| Sound and movies | Open | ENGN, INST and SEQG bank loaders relocate address tables. The full Linux build also has a 32-bit FFmpeg configuration. | Compare decoded PCM for an engine and a sequence, then verify streamed music and movie audio/video timing. |
| Saves and replays | Open | Save and replay serializers still run only in the full-game build. | Load an existing i686 save and replay on x64, write a disposable save, and load it back on i686. |
| Standalone game and libretro | Open | The x64 renderer has its own test executable. Game startup and libretro lifecycle work remain. | Boot user content, complete a race and replay, then verify core load, frame stepping, audio, input and unload/reload. |

## Next game integration

1. Read the fitted tire sizes from the equipment and drivetrain data and pass each axle’s width, outer radius and sidewall height through the game’s profile calculation. GTCI supplies brake IDs, radius, offset and caliper angle. The standalone fixture currently uses the T447 default tire profile, a fixed tread phase and zero brake clearance adjustment. [Drivetrain tire dimensions](src/game/car/physics/T293_drivetrain_spec.cpp) · [Race car setup](src/game/car/model/T180_race_car_model.cpp)
2. Connect the race wheel draw and its wheel-to-car transforms, brake fit, lighting, shadow pass, heat glow, blur and distance levels. The fixture renders the front and rear assemblies in separate inspection views. CPU verification covers the shadow strip. [Race wheel draw](src/game/car/model/T449_race_tire_model.cpp)
3. Connect the game’s race and menu ModelSet interpreter, materials, paint variations and reflection passes. The car check uses the highest detail and decal textures. [ModelSet interpreter](src/engine/gfx/T451_model_set.cpp)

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
