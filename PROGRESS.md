# Progress

## 2026-12-06: Modern toolchain and CI fixes (PR #1, merged)

### Done

- **GCC 14 / binutils 2.43 support.** STM32 firmware and simulator now build with
  arm-none-eabi-gcc 14.2.1 and host GCC 14.
  - Added missing `<algorithm>` include (`stm32/os/os.cpp`, `stm32/drivers/ClockTimer.cpp`)
    and `<memory>` include (`sim/sim/TargetTrace.cpp`).
  - Removed the capture-default `[&]` from the namespace-scope profiler task lambda (`Sequencer.cpp`).
  - `.map` files are now generated with `-Wl,-Map` at link time instead of relinking the
    finished ELF with bare `ld`. Newer `ld` rejects that. This also removed the
    "cannot find entry symbol _start" warnings.
  - Fixed `findVoice()` in `MidiCvTrackEngine.cpp`, which returned a `std::array`
    iterator as a pointer. That breaks with libc++ (Emscripten).
- **CMake.** The minimum version is raised from 3.0 to 3.13, because CMake 4 rejects versions
  below 3.5 and `LINK_OPTIONS` needs 3.13. Added the missing `POST_BUILD` to the
  sim assets symlink command (CMP0175).
- **System toolchain.** New `make setup_stm32_system` target sets up the STM32 builds
  with the arm-none-eabi toolchain on `PATH`, without downloading the bundled GCC 6.3.1.
  `make setup_stm32` still uses the bundled toolchain.
- **CI** (`.github/workflows/ci.yml`):
  - The STM32 job installs Ubuntu's `gcc-arm-none-eabi`, newlib and libstdc++ packages
    and uses `setup_stm32_system`.
  - Replaced the retired runners: `macos-11` → `macos-latest`, `ubuntu-20.04` → `ubuntu-latest`.
  - `actions/checkout@v3` → `@v4`.
  - The Linux sim job runs `apt-get update` before installing its dependencies.
  - All four jobs pass: STM32, sim Linux, sim macOS and sim WebAssembly.

### Verified

- STM32 release with GCC 14.2.1 (local) and GCC 13.2 (CI): all targets build, deploy works.
- STM32 release with the bundled GCC 6.3.1: the firmware is byte-identical to before the changes.
- Simulator (Linux, local and CI): builds, including the Python `testsim` module; 8/8 tests pass.

### Open

- [ ] Test the GCC 14 firmware on real hardware (`UPDATE.DAT` via SD card).
- [ ] Optionally open a PR to upstream `westlicht/performer`.
- [ ] Clean up the remaining compiler warnings (31× `-Wmisleading-indentation`, 4× `-Wclass-memaccess`,
      `-Wstrict-aliasing`, `-Wunused-but-set-variable`, bootloader `printf` clashing with the
      built-in declaration).
- [ ] `scripts/deploy` uses `#!/usr/bin/env python`; consider changing it to `python3`.
- [ ] CI runs twice on PR branches (`push` + `pull_request`); consider limiting `push` to `master` and tags.
- [ ] Local dev setup: `make tools_install` downloads an x86-64 toolchain, which runs only
      under emulation on ARM64 hosts. Prefer `setup_stm32_system` there.

## 2026-12-07: Gen tracks, phase P1 (branch `feature/gen-track`)

T-1-style algorithmic tracks from the shared MIT library libgen (`~/libgen`,
also used by the MIDIbox SEQ V4+ fork). Plan: `~/T1_algorithmic_tracks_plan.md`.

### Done

- `src/libs/libgen/`: vendored copy of libgen (commit c36e1b6, MIT), compiled
  with the sequencer sources.
- Model: `Track::TrackMode::Gen` (serialised as 3), `GenTrack` with one
  `GenSequence` per pattern (+ snapshot). A `GenSequence` holds libgen's
  `gen_track_t`; it is saved as libgen's versioned packed block with a length
  byte (`ProjectVersion::Version32`). Parameters are edited by libgen
  parameter ID; pulses and rotate stay within the steps, the pitch menu is
  kept as entered. Pattern copy/paste and clear work.
- Engine: `GenTrackEngine` calls `gen_tick()` every 2 engine ticks (96 PPQN)
  from the start of a bar, on a sanitized copy of the parameters. Mono: one
  gate and one CV (lowest note of a chord, CV = (note - 60) / 12), queued in
  time order; swing applies. Muted tracks keep generating without gate/CV.
  The MIDI output follows gate/CV as for note tracks.
- UI (minimal): the Sequence and Track pages of a Gen track show all
  generator parameters as a list (`GenTrackListModel`; division, scale,
  style, phrase, groove and note names).
- Tests: `tests/ui/gentrack.py` (parameters, playback with gate count and
  CV, chord -> lowest note, mute, save/load round trip, editing on the Track
  page). Python bindings: `Track.genTrack`, `writeBytes/readBytes`,
  `GenSequence`, `PlayState.muteTrack`, `Engine` gate/CV/activity.
- Simulator window: falls back to no multisampling when the OpenGL driver
  has no 8x MSAA visual (Mesa llvmpipe on X11: window creation failed, then
  "Failed to create NanoVG context!" and a segfault).
- Simulator start: if `assets/` is not in the current directory, the
  simulator changes to the nearest directory above the executable that has it
  (before, starting it elsewhere gave a white panel without labels).
- Simulator encoder: Up/Down arrow keys turn it (Space presses it, as
  before); scrolling uses SDL's fractional values, so slow trackpad scrolls
  add up instead of being lost.
- Fixed the `tempo`/`swing` Python setters (pybind11 doesn't use the default
  `routed` argument); `test_edit_swing`/`test_edit_tempo` failed before.

### Verified

- Simulator UI tests 9/9 (6 new), unit tests 8/8 (ctest).
- STM32 release (STM32F405RGT6: 1 MB flash, 128 KB RAM + 64 KB CCM):
  text 355,040 B, .data 6,180 + .bss 100,824 = 107,004 of 131,072 B RAM,
  CCM 42,448 of 65,536 B, `sequencer.bin` 373,596 B. The GCC 14 build
  (`build/stm32/release-gcc14`) builds without warnings in the new code,
  `sequencer.bin` 362,972 B. Gen adds 256 B of static
  buffers; the track container does not grow (`GenTrack` ~1.2 KB).
- Engine stack (-fstack-usage): `GenTrackEngine::tick` 200 B, `gen_tick`
  280 B, whole Gen path about 1.2 KB of the 4,096 B engine task stack.

### Open

- P2: G2-G5 UI, polyphony (voices over several CV outputs and MIDI), routing
  targets. P3: cycles, locks, random lanes. P4: CC/FX tracks, docs, CHANGELOG.
  P5: hardware test (CPU via engine profiler, `UPDATE.DAT`).
- Mono gate: overlapping notes are legato (no retrigger), as for note tracks.
- Older firmware has no check for newer project versions and misreads Gen
  tracks (as for any version bump).
- The sanitized copy is made every generator tick; measure the CPU load on
  hardware (P5).
