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
