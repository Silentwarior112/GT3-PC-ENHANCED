# Open Tourist 3

<p align="center">
  <img src="logo.png" alt="Open Tourist 3" width="360">
</p>

[Open Tourist 3](https://github.com/portare-ch/OpenTourist3) is a standalone port for Linux and Windows. It uses the `GT3 Enhanced engine` from the [Gran Turismo 3 Decompilation](https://github.com/Silentwarior112/gt3-decomp).

Thank you @MisukaM @Hatersbby for testing

## How to install
Download the compiled package, or compile from the source code with `build.cmd`.
Then open the launcher, extract the game files from any of the three main versions
or run the game from a disc file directly,
configure the settings, and play.

## Native Linux port

The Linux port is under development. The standalone Vulkan game runs on x86-64 and i686.
Both builds use **KMS/DRM only** for display output. X11, Wayland, offscreen and dummy
video backends are disabled. Run the game from an active text console with
access to the DRM card and input devices. SDL3 handles the console, input and
audio. **`gt3pc_vk` runs the game through direct Vulkan 1.4.** The `gt3pc`
command also starts this renderer. Fonts use FreeType and mod media uses FFmpeg.
The standalone ARM64 port targets the M4 Pro MacBook first and the Retroid Pocket Nova second. [Port roadmap](ROADMAP.md)

Build the native x86-64 game with Clang and the native development libraries.

```sh
cmake --preset linux-x64-game
cmake --build --preset linux-x64-game
ctest --test-dir build/linux-x64-game --output-on-failure
build/linux-x64-game/bin/gt3pc_vk --data /path/to/installed-game
```

The tested disc, race results and remaining compatibility checks are in the [x64 port tracker](x64_port.md).

The i686 build requires CMake 3.25+, Ninja, GCC/G++ with 32-bit multilib support,
Make, EGL headers, Vulkan 1.4 headers, glslc, DXC (the
`directx-shader-compiler` package on Arch), spirv-val, and 32-bit libdrm, GBM,
zlib and C/C++ runtime development libraries. Runtime needs a 32-bit Vulkan loader/driver,
DRM/GBM, and an SDL-supported audio backend. The build uses `patch` for the bundled SDL KMS driver. CMake downloads the remaining
pinned dependencies with SHA-256 verification into `third_party/`.

```sh
cmake --preset linux
cmake --build --preset linux -j
ctest --test-dir build/linux --output-on-failure
build/linux/bin/gt3pc --video-info
```

The direct Vulkan backend has a separate KMS test executable. Run it from the text console:

```sh
build/linux/bin/vulkan_test --game-shaders
build/linux/bin/vulkan_test --commands
build/linux/bin/vulkan_test --vu1
build/linux/bin/vulkan_test --effects
```

The first test checks the game's shared shaders with texture sampling and
dual-source blending. The second executes the shared GS command-list format:
texture uploads, depth clears and tests, alpha-test failure passes, destination
alpha tests, blending, channel write masks, target copies and resize retirement.
It also checks recorded Tex1 uploads and texture sources against live tables
that have moved since recording. The third checks the VU1 model shaders and
executes an original-format VIF model packet through the command executor.
All verify GPU pixel readback and enable Vulkan synchronization validation by
default; install the 32-bit validation layers for this 32-bit executable.
The effects test includes palette planes, flare visibility, depth framebuffer
copies, overlapping uploads and region-repeat point/bilinear addressing. The
command/model checks also exercise internal resolution changes, field-height
coordinates, depth preservation across differently sized effect targets,
and reuse of a model address with replacement packet data.
DXC compiles HLSL to SPIR-V at build time. The direct backend also executes GIF
packets and post-processing and is connected to the actual game. Runtime
correctness and performance work remains; successful fixtures do not establish
full race/replay parity.

Run `build/linux-x64-game/bin/gt3pc_vk` to use the x64 game with installed content.
It applies `[Graphics] RenderScale` to the picture's output size, including
field-height buffers. Presentation uses linear filtering, vector fonts rasterize
at the output scale, and decoded textures persist in a bounded content cache.
Set `GT3PC_VULKAN_VALIDATION=1` for diagnostic validation; leave it unset for
performance measurements. Set `GT3PC_METRICS_FILE=/tmp/gt3pc-metrics.json` to
enable performance collection. The [monitoring setup](tools/metrics/README.md)
includes the dedicated **Open Tourist 3** Grafana dashboard and exporter.
For lower driving latency on high-refresh displays, enable **F2 → Display → Low Latency Driving**
or set `LowLatencyDriving=on` under `[Graphics]`. Live races then draw on simulation ticks,
usually 59.94 Hz on the US disc. Replay interpolation is available in either setting.
[Latency measurements](x64_port.md#controller-latency)

For remote KMS diagnostics, sending `SIGUSR1` to the running game requests a
normal game screenshot; `SIGTERM` closes it through the SDL event loop.

The native launcher is a command-line installer and starter. To prepare a disc
for direct playback, or extract and convert it, use one of:

```sh
build/linux-x64-game/bin/gt3launcher --disc /path/to/game.iso
build/linux-x64-game/bin/gt3launcher --install /path/to/game.iso
```

ISO and CHD images are supported. Then, from the text console, run
`build/linux-x64-game/bin/gt3launcher --play`. The i686 launcher accepts the same
options. F2 opens the game's settings and bindings.
`SDL_KMSDRM_DEVICE_INDEX=1` selects `/dev/dri/card1` if the automatic selection
needs overriding. `[Display] Width`, `Height` and `Refresh` in the INI select a
supported mode. **F2 → Display → Output Refresh Rate** lists the rates available
at the current resolution and saves the selection for the next launch. **Auto**
uses SDL's default. For 120 fps driving, select **120 Hz**, turn **Low Latency
Driving** off and set **Frame Rate Cap** to 120 fps or off. Restart the game.
The race renderer interpolates between the roughly 60 Hz simulation ticks.
Menus and movies retain their own cadence. F3 shows the render frame rate.
The Linux log records the Vulkan scanout rate independently.
Mesa uses linear scanout buffers by default to avoid a tiled-framebuffer
rejection observed with 32-bit RADV on the RX 9070 XT. Scene rendering stays
on the GPU. `GT3PC_KMS_SCANOUT=native` selects the driver's usual scanout path.

Settings are in `$XDG_CONFIG_HOME/gt3pc/gt3pc.ini` (normally
`~/.config/gt3pc/gt3pc.ini`). Data, saves, screenshots and logs are in
`$XDG_DATA_HOME/gt3pc/` (normally `~/.local/share/gt3pc/`). `--data` selects an
existing installed data folder and `--shared` selects a settings folder.

`cmake --install build/linux-x64-game --prefix /your/prefix` installs the x64 game,
launcher, compiled SPIR-V shaders, native libraries, language catalogues, demo
overrides and licence notices. Use `build/linux` for an i686 package. Each needs
the system Vulkan driver and DRM/audio libraries for its architecture.

For diagnostics, `gt3pc --renderer-test --run-for 10` loads the packaged
shaders, verifies an overlay pixel through GPU readback, presents a KMS frame,
and writes `screenshots/renderer-test.png`. `gt3pc --run-for 30 --capture-on-exit` bounds
a real-disc boot and requests a screenshot before closing. During a bounded
test, `--test-keys '8:Return,12:Z'` injects short keyboard presses at those times.
The automated host,
scheduler and backend checks pass, including separately tested PNG and
H.264/AAC decoding. Direct KMS presentation and a bounded real-disc boot pass
with the scanout workaround; complete menu/race graphics and gameplay remain
under validation.

The Windows launcher GUI and its managers are not ported yet; mod movie
decoding currently uses FFmpeg on the CPU. Hardware controller force feedback,
multiple displays and console switching still need live testing. Windows-only
development tools are outside the default Linux build.



# Game features

<p align="center">
  <img src="ss1.PNG">
</p>









### Graphics quality
- The renderer uses the original disc assets and supports higher internal resolutions. The [x64 port tracker](x64_port.md) records comparisons with PCSX2's software renderer.
- Fully dynamic aspect ratio control: HUD and Field of view re-calibrate automatically.
<p align="center">
  <img src="ss3.PNG">
</p>


### Performance quality
- Optimized for PC, with some multi-threading implemented to produce very high and consistent frame rates.
- True High Frame Rate support

<p align="center">
  <img src="ss2.PNG">
</p>

### Launcher
- The launcher is a lightweight 640x360 window that holds the settings and access to managers
(Mods, Textures, Saves, etc.)
<p align="center">
  <img src="ss6.PNG" alt="Windows launcher settings in an earlier build"><br>
  Windows launcher in an earlier build
</p>

```
The launcher's background is `launcher_bg.png`.
Both the launcher and the main executable use `gt3pc.ico` for their program icon.
The background and icon are embedded into the programs when built. Changing them requires
compiling the source again (run build.cmd)
```

### Languages
- The launcher and the in-game settings overlay menu are localized for multiple languages,
  and the game's language depends on the regional variant:
```
- The launcher and overlay menu support 9 languages, English is the base language, and all other
  languages were translated via an automated process from English, so the quality may not be perfect for
  other languages:
  - English
  - Français
  - Deutsch
  - Italiano
  - Español
  - 日本語
  - Русский
  - Português
  - Polski

- Editing the codebase has been made safe in this regard too: Any new strings added will be checked by
  `build.cmd` and `Build Mod Plugin.cmd` and prompt you in the command line interface to translate them
  to the other languages with a streamlined process: You can manually input the translations as it asks
  you, or you can export the untranslated strings to a file (good for automated processes), or you can
  skip translating them and continue to build the executable.

- The game's own language support is largely confined by its regional variant. Each variant has unfinished
  or missing assets for languages it never officially supported, so using an unexpected language will run
  into any gaps in the localization assets. Additionally, for languages that were never supported by the original game,
  you would have to update the executable and also create all of the localization assets for it, which
  is relatively involved to do, including separate menu graphics and scripting with the translated strings.

```

### Game Engine
- A mild hybrid between the original GT3 engine, and the additional backend features from GT Concept
```
Gran Turismo Concept had significant engine updates and even some improvements and bug fixes to the physics,
however NONE of the physics-related things carried over from GT Concept are enabled. They are available in the code
as toggles at src\include\game\enhanced\<all files inside the folder>

The significant features used are:
 1. Some replay camera behavior
 2. GTC's zoom button in replays with Triangle
 3. Some sound-related updates in relation to the camera
 4. All HUD-related updates, except for the change in the needle's appearance
 5. Car animation system, mainly for the Toyota Pod
```
- Additional game engine features:
```
- Suspension ride height fix: Cars can have different front and rear heights + fixed slope logic
- Dynamic Brake model positions: Wheel models can push the brake model back to prevent the models clipping into eachother
- More cars in a race: Up to 32 cars. 1st - 6th are still the only results counted, anything lower than 6th is considered a 6th placement.
- Optional Rev Cut behavior: Realistic mode.
- Optional Gear Shift behavior: Realistic mode, and Realistic + Clutch mode
- Clutch support
- H-shifter support
```
- Options menu via the Hotkey (Default is F2 or the controller's Home Button)
<p align="center">
  <img src="ss5.PNG">
</p>

```
  + Display
  + Graphics
  + Cameras: Adjust FOV, enable cockpit cam, calibrate / edit / add new race cameras
  + Split Screen layout: Horizontal, Vertical, or a Separate monitor
  + Audio output / Volume
  + Game settings and modifiers
  + Challenge Modes
  + Controls: Deadzones, toggle between using the wheel or gamepad if both are connected
  + Debug: Developer cheats
  Interface Language Selector (Options menu & the Launcher)
  Take Screenshot
```
- Escape menu via the Hotkey (Default is Esc or holding the controller's Home Button for a few seconds)
```
  - Restart
  - Restart as New Game
  - Exit
```
- Debug Camera and Look-around support with the Right Stick during racing and menus
<p align="center">
  <img src="ss4.PNG">
</p>

```
Controls:
- Enter Debug Camera (Default is F7)
- Move
- Look
- FOV control
- Y-axis look toggle
- Ground Collision toggle
- Lock Camera (Holds camera in place and switches back to game controls)
```

- Unlimited cars in the garage
```
Extra list controls: Left and Right = 10
L1 and R1 = 100
```
- Race songs: Added .mp3 and .wav file support for custom music, and automatic .ads file conversion to .wav
- Song changer in races: Press the Hotkey to open it (Default is SELECT on the controller, or M)
  Use UP and DOWN on the Controller to change songs, SELECT to close
```
You can point the launcher's song manager to any file or folder on your system.
Alternatively, you can specifically place songs in the game data's bgm folder directly.
If you place .ads song files in the bgm folder, the launcher will convert the .ads
file to .wav and add it to the song database automatically.

bgm\
  mySong.mp3 (Launcher automatically adds the song to the game's database)
  songFromAnotherGT.ads (Launcher automatically converts and adds the song to the game's database)

In the launcher, you can enter the song manager to fix the song's metadata.
The automatic conversion only provides basic information

Note: The audio in original race songs were normalized to be as loud as possible, so
adding a normally mastered song will sound quiet. You can increase the race song volume in the Options menu (F2)
```
- Movies: Added standard H.264 .MP4 file support for mods
- .ipic preview frames: Changed to standard .png, and the game pre-caches them to memory on startup.
  When the game is installed, the launcher automatically converts ipic files into png.
  Any .mp4 files in the stream folder will get their 1st frame automatically cached.
  Any custom .pss files will require a manual insertion of a preview frame png.
```
[root folder]\cache\movie_frames\midfield.png <-- Cached 1st frame of stream\midfield.mp4

stream\
  opening.pss  <-- Original intro movie file
  opening.mp4  <-- Custom intro movie file will load instead if it exists
  course\
    akasaka.png <-- Preview frame for akasaka.pss (Arcade mode's Tokyo R246 course)
```
- Fonts: Added .otf and .ttf file support for mods
```
If you want to change the game's fonts, place the files like so:
font\system\
    sw_12.ttf
    sw_16.ttf
    sw_20.ttf
    sq_9.ttf
    kanji.ttf
font\menu\
    speed.ttf
    meter.ttf
    odo.ttf
    rank.ttf
    gearr.ttf

Tip: The game uses unicode values that ttf / otf files usually never use for certain symbols or characters. So a regular ttf / otf
will have a few missing symbols / characters. A good otf / ttf replacement will need to be customized, programs like FontForge can do so.
```
- Parameter Databases: Changed the proprietary formats to standard SQLite.
```
When installing game files, the launcher will automatically convert the proprietary
database format into SQLite.

To edit the database, get SQLite Studio and open the db files with it.

database\
  common.sqlite3 <-- Shared database data
  paramdb.sqlite3 <-- JP Region's database
  paramdb_eu.sqlite3 <-- Database for european group of regions: BR,FR,GR,IT,SP
  paramdb_us.sqlite3 <-- US Region's database

gameconf\
  demoplay.sqlite3
  product.sqlite3 <-- The game uses this one.
  product_test.sqlite3

text\
  realtime.sqlite3
```
- External Texture replacement system (Default hotkey is F10)
<p align="center">
  <img src="ss8.PNG">
</p>

```
> Toggle Replacements on/off in the popup window or the hotkey
> Toggle Texture Dumping with 2 modes: Select and All. Select allows finding one texture on-screen and dumping only that one.
> Pre-Cache mode: Allows caching texture replacements for better performance. Keep it off while making replacements.
> Compression: Turn on to save disk space
> Refresh Button / Texture selector in the popup window

- Dumped textures go into the tex_replacements folder, under either dumps, or dumps_selected.
- When dumping textures in All mode, they only dump upon being loaded into memory.
- To use replacements, add a texture replacement folder in the textures manager in the launcher.

- Textures are hashed by content only, so no ghost / duplicate dumps can occur.
```
- Mod manager
```
The launcher features a manager for mod folders.
Mods that have unique game files specific to it are added here.
Mod folders can use `mod.png` and `mod.txt` for its thumbnail image and description.
The manager also has a template mod folder maker.
```
- Texture pack manager
```
The launcher features a manager for texture packs.
Texture pack folder can use `mod.png` and `mod.txt` for its thumbnail image and description.
```
- I.Link is untouched.
```
Online functionality will not be added to this project.
If you want to make an online version of this, see the plugin system below
```
- Game Engine Plugins
<p align="center">
  <img src="ss7.PNG" alt="Windows engine selector in an earlier build"><br>
  Windows engine selector in an earlier build
</p>

```
Open Tourist 3 supports overrides of the launcher and game executable with its engine plugin system.
A custom launcher and executable can be created and integrated into the base launcher as a selectable game engine
in its own folder alongside the Open Tourist 3 engine.

This allows easy support for mods that make engine changes without over-complicating the installation process.
Because custom engines fully override the default launcher and executable, mods can have fully custom launchers
and their own settings. All engines share the same gt3pc.ini settings file, so your settings are retained across
different engines. Only the game data (mod folders) are separately configured per-engine.

To make a custom build of this project as a plugin, simply run `Build Mod Plugin.cmd`, then find the output in `build/plugins`.
Inside the plugin's folder is `engine.txt`, this allows you to set the mod's title.
```

# Settings

### Display
- Windowed, Borderless, and Exclusive Fullscreen support
- Fully dynamic resolution
- Effective frame rate control: VSync (1-3 frame buffer), or Frame Time control
- Frame rate monitor
- Multi-Monitor Support: Play with multiple monitors
- Split-Screen Multi-monitor: 2-Player mode can make use of a 2nd Monitor
- Menus aspect ratio control
- Movie aspect ratio control

### Graphics
- Resolution: 10% - 400% Supersampling * The current window size
- Anti-Aliasing: FXAA, MSAA, AGSS
- Anisotropic Filtering: Up to 16x
- Detail: Can force the game to always use the best LOD
- Road Reflection Quality
- Road Reflection Resolution
- Car Reflections Quality
- Environment Map Detail / Resolution
- Depth of Field effect in replays
- Render distance modifier
- Showroom Wheel models in races
- Showroom Tire models in races

### Cameras
- Field of View modifiers
- Rear view mirror toggles
- Replay cameras during races
- Chase cam angle modifier
- Cockpit camera & settings
  - Use the car's showroom model while in the cockpit view (good for the few convertibles in the game)
- Custom Cameras: Create your own global camera or per-car cameras
  Position, tilt, angle, and rigidity settings

### Split Screen
- Split screen display modes

### Audio
- Volume controls
- Two audio output options: Kernel Streaming for ultra-low latency, or Windows WASAPI

### Game Settings
- Language
- Units
- Starting Credits: Default, 15,000, 18,000, custom
- HUD Settings:
  - HUD layout settings
  - HUD element color customizer
- Extra features and modifiers
  - Course Scaler: Distort tracks by scaling their x, y, or z axes
  - Prize Car Randomizer: Awarded prize cars are fully random, not seeded.
    - Prize pool includes unused cars found in the game's files and database, such as developer sample cars
  - Course Randomizer: GT Mode Races use a random course + Icon change to ?
  - Unrestricted wheels: Any car can enter the wheel shop
  - Buy cars not for sale
  - Cars in a race
  - Rev Cut behavior
  - Gear Shift behavior
  - Car Grip / Power / Tire wear modifiers
  - Surface modifiers

### Challenge Modes
- Money Decay: You lose more money each day. Can you stay ahead of the daily tax?
- Car Decay: Your cars become weaker each day. Find the optimal route to win every race.
- Course Shrinkage: Courses get smaller each day. Can you make it to the end before traffic jams?

### Controls
- Keyboard / Mouse, Controllers, and Wheels are supported
- Button mappings
- Deadzone calibration
- Hotkey mappings
- Debug Camera mappings

### Developer Settings
- Logging
- Fill garage: Gives every car in every color on a new game
- Fill money: A large amount of credits on a new game
- Unlock Arcade tracks: Unlocks every track in every mode, including ones that weren't available in certain modes
- Unlock all licenses: Sets a bronze medal on every license test
- Course forcer: Any race loads the selected course file instead.
- Lap forcer: Any race has this many laps.
- Race Time forcer: Any timed race lasts this long.
- Course Mode forcer: Forces a certain finish line position
- Race model in menus: Loads the race model of a car in menus w/ LOD level selector


# Technical

## File jumping + References in source code

### 1. Install the C/C++ extension in VS Code
In the Extensions view (Ctrl+Shift+X), search for C/C++ by Microsoft. This is what does the jumping.
### 2. Run `setup.cmd`
It installs or completes Visual Studio Build Tools; expect a UAC prompt and an installer window the first time.
Then it sets up build\. That step writes build\compile_commands.json, the file navigation needs. You don't have to build the game first.
### 3. Open the repo in VS Code with File > Open Folder.
The shipped .vscode/settings.json finds the compile database relative to the folder you open.
### 4. Let it index.
The first time, the status bar shows IntelliSense working through ~650 files for a few minutes. After that, it opens instantly.
If the CMake Tools extension is installed and offers to configure the project, decline. It isn't needed, and its default settings may try a 64-bit setup in build\, which this project refuses.

### 5. Usage
| Key | Function |
| -------- | -------- |
|F12 / Ctrl+click	|	go to definition
|Alt+F12			|	peek the definition in place
|Shift+F12			|	find all references
|Alt+← / Alt+→		|	back / forward through your jumps
|Ctrl+P				|	open a file by name
|Ctrl+T				|	find a function or class anywhere

Adding or renaming source files needs nothing extra: the next build.cmd updates the compile database by itself.

### 6. If jumping doesn't work
- No build\compile_commands.json: run setup.cmd or build.cmd again.
- Wrong folder open: File > Open Folder on the repo root itself.
- Results look stale or incomplete: Ctrl+Shift+P, then C/C++: Reset IntelliSense Database, then let it re-index.
- A .vscode\c_cpp_properties.json exists (VS Code sometimes offers to create one): its settings win over the shipped one. Delete it, or add "compileCommands": "${workspaceFolder}/build/compile_commands.json" to it.
