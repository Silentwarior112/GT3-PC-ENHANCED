# Linux controller latency benchmark

Time a virtual SDL3 gamepad press against a change to real game pixels. The input
timestamp is taken immediately before SDL accepts the button change. The observer
reads the primary KMS framebuffer on a separate render context and timestamps the
first read containing the expected response. Both timestamps use CLOCK_MONOTONIC.
Each per-press CSV row includes both timestamps, their difference and the run's measured KMS output mode.

Run on an SDR Linux KMS output from a second terminal or SSH session. Build the
two test libraries with the SDL3, GBM, EGL, GLES and libdrm development packages.
The observer needs Python 3 and NumPy.

```sh
session=$(mktemp -d)
cc -std=c11 -O2 -Wall -Wextra -shared -fPIC tools/latency/virtual_pad.c \
  -o "$session/pad.so" $(pkg-config --cflags --libs sdl3) -pthread
c++ -std=c++17 -O2 -Wall -Wextra -shared -fPIC tools/latency/kms_pixels.cpp \
  -o "$session/kms.so" $(pkg-config --cflags --libs gbm egl glesv2 libdrm)
```

1. Use `modetest -p` for the GPU driving the display to find its active CRTC ID.
   Set `crtc` to that numeric ID. Use one output, a fixed resolution, SDR RGB
   and original 4:3 menu geometry. Match game speed, physical output mode and
   variable-refresh setting across runs. The observer prints the active CRTC
   timing and VRR property separately from the framebuffer dimensions. It also
   reports the measured mean vblank rate when the driver provides counters.
2. Run the command below, navigate to **Arcade Mode → Single Race** and leave
   **Single Race** highlighted in the list above **Time Trial**. Press Enter in
   the observer terminal. The test alternates D-pad Down and Up 32 times. It
   checks the initial selection before each press and detects the gold highlight.
3. For driving, change `menu` to `throttle` and use a new CSV and socket path.
   Start a six-car Super Speedway Arcade race in bumper view with the analog HUD.
   Let the field drive away and stop at idle. The test holds the brake and applies
   24 accelerator pulses. It waits for the needle to return to idle before each
   press, then measures when half the red pixels leave its calibrated idle position.

```sh
python tools/latency/measure.py menu --crtc "$crtc" --reader "$session/kms.so" \
  --pad "$session/menu.sock" --csv "$session/native-menu.csv" \
  --launch env LD_PRELOAD="$session/pad.so" OT3_TEST_PAD="$session/menu.sock" \
  build/linux-x64-game/bin/gt3pc_vk --data /path/to/installed-game --new-game
```

For the retail reference, select the Software renderer in PCSX2, enable SDL input and bind Pad 1 Up/Down to the virtual pad D-pad,
Cross to FaceSouth and Square to FaceWest. Use a private profile and the same
retail disc. Set the GS renderer, VSync and optimal frame pacing explicitly.
Run PCSX2 fullscreen through Gamescope’s DRM backend. Supply the gamepad
environment to the emulator process. For example, replace the `--launch` part
above with the following, using a fresh socket path in both arguments.

```sh
--launch gamescope --backend drm -w 1440 -h 1080 -W 1920 -H 1080 -r 120 --adaptive-sync -- \
  env LD_PRELOAD="$session/pad.so" OT3_TEST_PAD="$session/pcsx2.sock" \
  pcsx2-qt -datapath /path/to/test-profile -nogui -fullscreen -- /path/to/disc.iso
```

The observer needs permission to duplicate the DRM owner's file descriptor
using `pidfd_getfd`. With `--launch` the observer is its parent and stops the
launched process when finished. For an existing benchmark session, use
`--owner PID` in place of `--launch ...`. Supply the game PID for direct KMS,
or the compositor PID for Gamescope. Start observation with the scene ready.
The controller prints its socket path when attached. Use an ordinary
unprivileged executable that loads the test library.

Trials have deterministic randomized spacing. The reported p95 uses nearest
rank. To check the native build against an emulator capture on the same output,
add `--reference /path/to/pcsx2.csv` before `--launch`. The run must use the same
scene, trial count, output timing and VRR setting, and beat the reference on both median and p95. A missing
response or unexpected starting state also fails the run. Framebuffer
selection can precede physical scanout, and polling and pixel readback add some
observation time. Controller transport, panel scanout and pixel response require
an external button-to-photon test. The tachometer includes the game's engine
and instrument response. [Measured results](../../x64_port.md#controller-latency)

The Linux controller regression runs headless with `ctest --test-dir build/linux-x64-game -R controller_tick --output-on-failure`.
It changes a virtual controller between game reads, checks the first read after
a press, release or steering-axis change, and checks that a short tap sampled by
the worker reaches exactly one game tick. It also exercises a named device and
a virtual wheel.
