# Native x64 port tracker

The playable reference is the Linux i686 build of `gt3pc_vk`. The `linux-x64` preset currently builds the direct Vulkan renderer, the game’s strip builder, model and texture tools, and scheduler tests as native x86-64 binaries. Booting the game, driving a race, and playing a replay on x64 are open milestones. The eventual delivery target includes a native libretro core. [Project roadmap](ROADMAP.md)

## Subsystem status

“Verified” applies to the operation in the evidence column. “Partial” means an x64 implementation runs but still has an open game-facing dependency. “Open” means this tracker has no x64 acceptance result for that subsystem.

| Subsystem | Status | Current evidence | Next acceptance check |
| --- | --- | --- | --- |
| Linux build and dependencies | Partial | Separate x64 build directory, KMS-only SDL3, native Vulkan loader and SPIR-V shaders. The `linux` preset builds both i686 game executables. | Build the remaining platform libraries for x64, especially FFmpeg, then link the standalone game with the direct Vulkan backend. |
| File addresses and fixed layouts | Partial | The game’s outer car header stays 24 bytes and survives copying. Bounded readers resolve the body, embedded tire and wheel, and GTM1 tables. Tests cover distinct saved bases, backward references, subfile bounds and host addresses above 4 GiB. | Inventory the remaining relocation sites by file type. Keep disk and save sizes explicit as host objects acquire native pointers. |
| VIF model inspection | Verified for sampled formats | `mdldump` traverses GTM1, wheel, car, course, sprite and bare VIF data without rewriting the file. Real-data comparisons are recorded below. | Add other regions and runtime-generated model packets to the comparisons. |
| Game model loading and drawing | Partial | Two real cars load, draw their textured body and wheel, release and reload at the same address. The command list owns the bytes through execution. Both x64 captures match i686. | Connect the mutable ModelSet interpreter and its material, reflection and animation state to a live car draw. |
| Generated tire, brake and meter packets | Partial | The game’s T448 writer emits movable VIF packets on x64. A long strip and a brake-style packet with external positions match i686 and the PCSX2 scalar unpack reference. | Feed T462 tire geometry and T449 brake disc and caliper builders into the x64 renderer. Check their callbacks and posed positions. |
| Textures, palettes and fonts | Partial | File-backed Tex1 decoding and command recording run on x64. A recorded upload retains the original transfer table. The reload fixture draws body textures and the wheel’s external face slot from owned files. | Port VRAM relinking, font and image-pack loading, and CLUT animation. Exercise a menu and a car paint change. |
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

1. Use the real front and rear axle specs from GTCI and the embedded GTTR tread to build the T462 outer, inner and shadow packets with the native strip writer. Check ordinary and F1 tires and the mirrored side. [Tire geometry](src/game/car/model/T462_tire_packet.cpp)
2. Draw T449’s brake disc and caliper with the positions supplied before each draw. Keep that position buffer alive through execution. Compare a complete wheel assembly against i686. [Race tire model](src/game/car/model/T449_race_tire_model.cpp)
3. Connect the game’s race and menu ModelSet interpreter, materials, paint variations and reflection passes. The current car check uses part zero, highest detail, a fixed diagnostic view and decal textures. [ModelSet interpreter](src/engine/gfx/T451_model_set.cpp)

## Using PCSX2 as a reference

PCSX2’s DMA code reads a PS2 address word, selects main RAM or scratchpad and returns a host pointer. For GT3’s native data, the corresponding boundary is the owning allocation. File records use their saved bases, and generated VIF parts use offsets from the start of each packet. Those offsets still resolve when the complete packet moves. [PCSX2 DMA address translation](https://github.com/PCSX2/pcsx2/blob/3428caf4004baaba2563d28d4e48b17d87877d3a/pcsx2/Dmac.cpp#L149-L175) · [GT3 generated packet writer](src/game/car/model/T448_strip_builder.cpp)

The PCSX2 scalar VIF unpacker also provides an independent check on which lanes an UNPACK writes or preserves. The strip fixture exercises scalar strip lengths, three-component positions and normals, and masked two-component texture coordinates. The verification history records the comparison. [PCSX2 scalar VIF unpacker](https://github.com/PCSX2/pcsx2/blob/3428caf4004baaba2563d28d4e48b17d87877d3a/pcsx2/Vif_Unpack.cpp#L22-L96)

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

To repeat the real-car check, point `A` and `B` at two extracted, distinct car files. The command loads A, B, then A again in one allocation. It checks both views have visible geometry, B changes the frame, and the two A readbacks are identical. Reverse the inputs to save a reference for each car.

```sh
A=/path/to/cars/day/am0006
B=/path/to/cars/day/ho0022
for target in linux linux-x64; do
    build/$target/bin/vulkan_test --cars "$A" "$B" --output "/tmp/gt3-$target-am.ppm" || exit 1
    build/$target/bin/vulkan_test --cars "$B" "$A" --output "/tmp/gt3-$target-ho.ppm" || exit 1
done
cmp /tmp/gt3-linux-am.ppm /tmp/gt3-linux-x64-am.ppm
cmp /tmp/gt3-linux-ho.ppm /tmp/gt3-linux-x64-ho.ppm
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

For each subsequent port, update the affected row and append the build, content or fixture, and observed comparison to the verification history.
