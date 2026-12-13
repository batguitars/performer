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

## 2026-12-07: Gen tracks, phase P2 (branch `feature/gen-track`, commit ec87733)

Polyphony, track settings, sectioned sequence page and routing targets.

### Done

- Engine: `GenTrackEngine` plays 1-8 voices. A note takes a free voice
  (released longest ago), else the oldest voice not started on the same tick.
  Notes starting together are handled lowest first, so with fewer voices than
  notes the lowest notes play. Note offs carry a note id, so a stolen voice is
  not released by the old note's off. One sorted event queue (64 entries;
  note offs before note ons at the same tick).
- Outputs like a MIDI/CV track: gate per voice; CV outputs carry the pitch of
  all voices, then (signals "Pitch+Vel") their velocity (0-5 V).
- MIDI output per track (Off, MIDI ch 1-16, USB ch 1-16): polyphonic note
  on/off with velocity; nothing is sent while muted. Notes are released on
  stop, reset and voice stealing.
- Track page: Voices, Signals, MIDI Out. Saved with the track (Version33;
  Version32 projects load with 1 voice, pitch only, MIDI off).
- Sequence page (`GenSequencePage`): F1-F5 select Rhythm, Pitch, Voice,
  Repeat, Groove; the flags are shown as switches (Poly/Mono, Up/Down,
  Choke/Tail). Context menu: Init, Copy, Paste, Duplicate, Route. Gen
  sequences have their own clipboard type.
- Routing: Transpose and Rotate (existing targets) plus new targets Gen
  Pulses, Velocity, Sustain, Voicing, Repeats, Range, Accent, Probability
  (serialised 28-35). A routed value replaces the pattern's value at playback
  (track wide); the page shows the routed value with the route marker and
  locks editing.
- Python bindings: voices/voiceConfig/setMidiOutput, Gen routing targets,
  per-voice `gateOutput`/`cvOutput`, `genVoiceNote`, and
  `Environment.takeMidiOutput()` (records the simulator's MIDI output).
- Tests: 8 new in `tests/ui/gentrack.py` (sections, track settings + save/load,
  poly voices, fewer voices than notes, velocity CV, MIDI output with matching
  note offs, no MIDI when muted, routing).

### Verified

- Simulator UI tests 16/16 (two full runs), unit tests 8/8.
- STM32 release (GCC 6.3.1): text 361,320 (+6,280), data+bss 107,052 of
  131,072, CCM 47,076 of 65,536 (+4,628: the larger track engines), bin 380,184.
  GCC 14: bin 370,148.
- Engine stack: `GenTrackEngine::tick` 216 B, `noteOn` 64 B; the Gen path
  stays about 1.3 KB of the 4096 B engine task stack.

### Notes / open

- `Routing::isRouted()` flags are static: a test that adds a route must remove
  it again (the routing engine then clears the flag), or later tests see it.
- Routed values are track wide (all patterns), like the other track targets.
- Not yet checked on hardware: MIDI timing with 8 voices, CPU of the
  per-tick sanitize.
- P3: cycles, locks, random lanes UI; P4: CC/FX kinds, docs, CHANGELOG.

## 2026-12-08: Gen tracks manual (commit c24340d)

- `doc/GenTracks.md`: user manual for Gen tracks (P2 state): creating a Gen
  track, Track page (voices, signals, MIDI out), output numbering, the five
  Sequence page sections, routing targets, open items. To be updated with
  each phase.
- The SEQ V4+ has its own page: `apps/sequencers/midibox_seq_v4/doc/gen_tracks_manual.txt`
  in ~/mios32.

## 2026-12-08: Gen tracks, step keys (commit c24340d)

- Gen Sequence page: the step LEDs show the pulses (green) and the playhead
  (red, only for the pattern playing); step keys toggle pulses
  (`GenSequence::toggleStep()` -> `gen_toggle_step()`, as on the SEQ);
  Shift + Left/Right moves the 16-step window for tracks over 16 steps
  (shown on the section LEDs like note tracks). Shift + Left/Right in list
  edit mode no longer makes large steps there (Shift + encoder still does).
- testsim: `Environment.led(index)`; bindings `GenSequence.toggleStep/isPulse`.
- Tests: 4 new (pulse LEDs, step keys, step window, playhead). UI tests
  20/20 (two runs), unit tests 8/8.
- STM32: text 362,120 (+800), CCM 47,080; GCC 14 bin 371,428.
- Manual `doc/GenTracks.md`: section "Step keys".

## 2026-12-08: Gen tracks, phase P3 (cycles, step locks, retrigger, random lanes; commit e152639)

### Done

- Model: `GenSequence` holds libgen cycles (`gen_cycles_t`, 150 B) and step
  locks (`gen_locks_t`, 204 B) per pattern; `GenTrack` holds the random
  lanes (`gen_random_t`, 286 B) per track. Per pattern for all three would
  make a Gen track ~12.1 KB (> NoteTrack 9,136 B: +3 KB on all 8 tracks,
  ~24 KB RAM); this way the Gen track is ~7.6 KB, no RAM growth. Stored as
  libgen byte blocks with a length byte (Version34); older versions load
  with empty cycles/locks/lanes.
- Edit target (`GenSequence::EditTarget`): edits go to a cycle slot
  (`gen_cycle_store`), the locks of a step (`gen_lock_store`) or the own
  values (then `gen_cycles_follow`/`gen_locks_follow`, relative edit).
  Results: pool full, not lockable (page messages).
- Engine: `gen_tick_work()` with a static `gen_work_t` (248 B) shared by
  the tracks; cycles/locks of the playing pattern, random lanes of the
  track. `currentCycle()`, `randomPos()`.
- Sequence page: Shift + F1-F3 = STEPS (Step Keys mode Pulse/Lock/Retrig/
  Clear, Lock Step), CYCLE (Cycles, Edit Cycle, Step Keys Edit/Mute/Clear/
  Copy), RANDOM (Lane, Amount, Phase, Slew, Evolution, Rate). Header shows
  the target ("RHYTHM CY2", "ST5"), '*' marks own values of the target.
  Step keys/LEDs per section and mode; Random: keys 1-14 lanes, 16 new
  values. Clipboard copies cycles and locks (sequence copy; the pattern
  paste dropped them until the review fix below).
- Tests: 11 new (cycles play/follow/mute, step lock plays, not lockable,
  random velocity lane, save/load, UI cycle edit/keys, lock/retrig, random).
  UI tests 31/31 (two runs), unit tests 8/8.
- STM32: text 376,528 (+14.4 KB: full libgen playback), data+bss 107,364
  (+312), CCM 47,092; GCC 14 bin 388,144. `GenTrackEngine::tick` 232 B
  stack + `gen_tick_work` 152 B and callees.
- Manual `doc/GenTracks.md`: edit target, step key modes, STEPS/CYCLE/
  RANDOM sections, lane table (checked against gen.c), routing order.

### Notes / open

- Random lanes are per track (SEQ: per pattern).
- A failing UI test makes the next test crash ("only one volume"): the
  traceback keeps the simulator alive. Run single tests to see all failures.

## 2026-12-08: Gen tracks, phase P4 (CC and FX tracks; commit 960b814)

### Done

- `GenTrack`: type Note/CC/FX, CC knobs (`gen_cc_t`, 328 B, per track:
  per pattern would exceed the NoteTrack size again), FX MIDI source and
  hold (Version35). Track page rows Type, MIDI In (FX), Hold (FX).
- Engine: CC tracks call `gen_cc_tick()` (presets on start, lane changes)
  and send CCs on MIDI Out; knob edits from the UI are sent from
  `update()` (also stopped, `gen_cc_touch()`); step key 16 sends presets.
  Knob values are CV outputs 1-14 (0-5 V). FX tracks take notes from
  `receiveMidi()` (MIDI source, `gen_fx_note()` with hold) and play them as
  the note menu (`gen_fx_menu()`), silent without notes. A type change ends
  the notes and restarts the generator (`syncKind()`, also when stopped).
- Sequence page: CC tracks get `GenCcListModel` (F1-F5 VALUE, CC#, PRESET,
  RANDOM, LANE), step keys 1-14 presets, 16 send; FX tracks show the held
  notes in the PITCH section.
- Fix (upstream bug): `TrackPage::_listModel` was uninitialised. A new
  simulator at the same address could keep the stale pointer, skip
  `setListModel()` and draw a list without track (segfault when the Track
  page of a Gen track opened in two tests in a row). Found with scratch
  tests; the ASan debug build did not show it (optimisation dependent).
- CHANGELOG.md: "Unreleased" section for the branch.
- Tests: 8 new (CC presets/lane, CC CV outputs, CC page edit sends, preset
  keys, FX plays held notes, FX silent, FX release/hold, Track page type +
  save/load). UI tests 39/39 (two runs), unit tests 8/8.
- STM32: text 386,944 (+10.4 KB), data+bss 107,544 (+180), CCM 47,824
  (+732: track engines); GCC 14 bin 398,960.
- Manual `doc/GenTracks.md`: types, Track page rows, CC tracks, FX tracks.
- `build/sim/asan`: Debug + AddressSanitizer build of the simulator (run
  tests with `PYTHONPATH=build/sim/asan/src/apps/sequencer/python` and
  `LD_PRELOAD=$(gcc -print-file-name=libasan.so) ASAN_OPTIONS=detect_leaks=0`).

### Open

- P5: hardware test (UPDATE.DAT), CPU load with 8 Gen tracks, MIDI timing.

## 2026-12-08: Gen tracks, review fixes (commit 86e999d)

### Done

- Pattern paste (Pattern page) wrote only the generator parameters: the
  target kept its own cycles, locks and retrigger steps. Now the whole
  sequence (`GenSequence::setData`, like the sequence paste).
- FX with Hold: keys released while the type was not FX (or on another MIDI
  input) were never seen, the key count stayed up and a held chord could
  not be replaced any more (new keys were added, beyond 8 ignored). The
  engine now forgets the held notes when the type or MIDI In (FX) changes;
  receiveMidi() checks this first, so a key right after the change is kept.
- testsim: `Model.clipBoard` (copyPattern, pastePattern, canPastePattern).
- Tests: 2 new (pattern paste with cycles/locks, FX key reset); both fail
  on the old code. UI tests 41/41 (two runs, release), 41/41 ASan, unit
  tests 8/8.
- STM32 release: .data 6,344 + .bss 101,200 = 107,544 (unchanged), CCM
  47,856 (+32); release-gcc14 builds.
- Review checked and found fine: save/load layout and versions, routing
  target numbers, note queue (no lost note offs), voice stealing, mute,
  stop, UI edits while playing (libgen bounds and sanitizes what it plays).

## 2026-12-08: libgen review fixes (libgen cfc2a23, commit 993f47b)

### Done

- libgen review fixes:
  - Raising the note count by ID (gen_param_set GEN_P_NUM_PITCHES) left 0
    in the new slots: the chord got C-1 and lost a note (60,0,0 played as
    0,60). New slots now get the note left there by a smaller count, else
    an octave above the highest (below the lowest near the top, else a
    free note). Affects the Performer's Notes row; the SEQ toggles notes.
  - The per-note random lanes (Vel., Pitch, Sus., Range, Acc., Tim.)
    changed the pulse but not its repeats (repeat louder / other pitch
    than its pulse). repeat_tick() now applies them too.
  - libgen tests 5,240 checks (2 new tests, both fail on the old code),
    ARM build clean. Manuals: Notes row, lanes change repeats.
- Performer: UI tests 41/41 (release and ASan), unit tests 8/8; STM32
  release .data 6,344 + .bss 101,200 (unchanged), .text 387,472;
  release-gcc14 builds.

## 2026-12-08: Gen UI review fixes (commit eaf4515)

### Done

- CC tracks: the context menu took ROUTE from the note list with the CC
  list's row (Knob 2 opened the Gen Pulses route; Knob 14 read past the
  note list's table when it was in RANDOM). ROUTE now uses the list shown:
  off for the CC knobs (`GenSequencePage::routeTarget()`).
- Test `test_cc_context_route_off` (fails on the old code). UI tests 42/42
  (two runs, release; ASan), unit tests 8/8; STM32 release and
  release-gcc14 build (.data + .bss unchanged).
- Manual: ROUTE is off on CC tracks.

## 2026-12-08: Gen Length, JUMP, lane lock, NEW PROB, CC step locks, routed LEDs (commit 646973a, libgen a5a8ec7)

### Done

- libgen storage version 8 (vendored copy updated).
- CYCLE row Length (Off, 1/16-1/2 bar, 1-64 bars); Shift + F4 JUMP (random
  start); Shift + F5 NEW PROB (new probability phase of the edit target).
- RANDOM row Lock: the lane keeps its values (no evolution, new values skip
  it).
- CC tracks: Shift + F1 STEPS: Steps, Division, Lock Step and the 14 knob
  values locked to the step; step keys select, Shift + step clears.
  `EditResult::OtherLocks` when the pool holds note locks (and the other
  way round). The CV outputs follow the locked values.
- Step LEDs show the routed Pulses/Rotate.
- Python bindings: GenTrack randomLocked/setRandomLocked/randomValues,
  GenSequence length/ccLock/setCcLock, Engine genCcStep.
- 7 new UI tests (`test_routed_pulse_leds` fails on the old LED code). UI
  tests 49/49 (release, ASan), unit tests 8/8; STM32 release (.data 6,380,
  .bss 101,200, CCM 47,968, .text 392,344) and release-gcc14 build.
- Manual: Length, JUMP, NEW PROB, Lock, STEPS on CC tracks, routed LEDs.
- Hardware checklist ~/gen_tracks_hardware_test.md, CPU estimate
  ~/gen_tracks_cpu_load.md (also in the mios32 work).

## 2026-12-08: Gen keyboard, harmony, free divisions, hand pulses (commit 848736b)

### Done

- PITCH section: step keys 1-12 are a one-octave keyboard (adds/removes
  notes of the menu in the edit target; keys 15/16 octave), rows Harmony
  (gen_harmony per turn) and Keyboard (octave). LEDs: notes in the menu
  (FX: the notes held).
- RHYTHM row Free Div., REPEAT row Free Time (ticks, Shift: steps of 24;
  in brackets while not used). At the section ends, so the rows above keep
  their places.
- STEPS row Hand Pulses (+added -removed): turning clears them
  (gen_clear_manual).
- GenSequence: toggleNoteIn/harmonyIn through editGenIn (own values with
  follow, or cycle/lock store), EditResult::NoChange; free division
  accessors; pulsesAdded/Removed/clearHandPulses. Python bindings.
- 6 new UI tests. UI tests 55/55 (release twice, ASan), unit tests 8/8;
  STM32 release (.text 396,104, .data 6,380, .bss 101,200, CCM 47,968)
  and release-gcc14 build.
- Manual: keyboard, Harmony, Free Div./Time, Hand Pulses; open items
  updated (new: the Gen user scale isn't editable here).

## 2026-12-08: Gen user scale on the PITCH keyboard (commit ec13948)

- PITCH row Keys Edit (Note Menu / User Scale): in User Scale, step keys
  1-12 toggle the semitones above the root and select Scale = User (the
  root stays; LEDs: scale notes, root yellow). GenSequence userScale /
  toggleUserScaleNote; binding userScale.
- Test `test_pitch_keyboard_user_scale` (also checks that a played D4 is
  quantized). UI tests 56/56 (release twice, ASan), unit tests 8/8; STM32
  release (.text 396,680, .data 6,380, .bss 101,200, CCM 47,972) and
  release-gcc14 build. Manual updated; the user scale open item is done.

## 2026-12-08: firmware for the hardware test (performer 8aef8ef)

- Clean STM32 builds of 8aef8ef: release (GCC 6.3) UPDATE.DAT 415,936 B,
  SHA-256 ceb678ecaea354d7...; release-gcc14 UPDATE.DAT 409,908 B,
  b20d09b5d32825d3... (.text 396,680, .data 6,380, .bss 101,200, CCM
  47,972).
- Hardware checklist ~/gen_tracks_hardware_test.md: new tests P2.4/P2.5
  (Free Div./Free Time), P3.6-P3.10 (keyboard, cycle slot, harmony, user
  scale, hand pulses); P1.3 now in the RHYTHM section. Manual status
  updated; open item: random channel lane.

## 2026-12-08: default Sustain 25 (libgen 3e67bcb)

- New Gen tracks start with Sustain 25 (gate half a step) instead of 50:
  at 50 and above a mono gate stays high from pulse to pulse, so the gate
  jack gave no separate triggers. Saved tracks keep their value.
- Manual: Sustain described as gate length (0 shortest, 25 half a step,
  50 one step, 100 16 steps). Tests: user-scale test sets Sustain 100,
  lock test expects 24. UI tests 56/56, unit tests 8/8.
- STM32 builds: release UPDATE.DAT 415,936 B, SHA-256 ca818a0f58f5fe95...;
  release-gcc14 409,908 B, bdd0df335324831e... The release build is flashed on the
  hardware with the ST-Link (OpenOCD, application only from 0x08010000;
  full flash backup in ~/performer_flash_backup).

## 2026-12-12: FX pass-through (Pulses 0)

- An FX track with Pulses 0 plays each key at once (held until release,
  new held-note path in noteOn: length 0 = no note off queued) and starts
  its repeats in libgen (gen_fx_thru_key()); only while running. The
  type belongs to the track here, so the engine sets playTrack.kind = FX
  before libgen's check. Stop, reset, type and MIDI-input changes forget
  the held keys.
- Test test_fx_thru (key at once, 3 repeats at 62.5 ms, note off on
  release, nothing when stopped). UI tests 57/57 (release, ASan), unit
  tests 8/8; STM32 release and release-gcc14 build (+~320 B RAM).
- Manual: FX "Pass-through (Pulses 0)"; hardware test P5.3.

## 2026-12-12: random channel lane (performer 6c046d6, libgen c22fe00)

- libgen lane 15 "Chan." (gen_random_t version 2): RANDOM step key 15. The
  MIDI note goes to the output channel + the event's offset; the voice
  keeps the channel for the note off. CV/Gate unchanged. FX pass-through
  keys use it too.
- Loading: the random block has its own length, a version 1 block (286 B)
  is read into the struct and upgraded (channel lane off); no project
  version bump needed.
- Tests test_random_channel_lane and test_load_random_lanes_v1. UI tests
  59/59 (release, ASan), unit tests 8/8; STM32 release (UPDATE.DAT
  421,032 B) and release-gcc14 (413,948 B) build.
- Manual: RANDOM section; hardware test P3.11.

## 2026-12-12: review (performer 9628052, libgen d81d871)

- Fixed: notes were dropped with long Sustain and full chords (8 voices,
  8 notes, 16 pulses, Sustain 100: 124 of 264 notes). Each note queued
  its note off for its whole length, also after its voice was taken
  again; these stale offs filled the 64-event queue. Voices keep their
  note off tick now, the queue holds note ons only. Test
  test_long_sustain_full_chords (fails on the old code: 124 != 264).
- Found during the fix: the SortedQueue holds QueueSize - 1 events (a
  full one looks empty); the guard is QueueSize - 1. Test
  test_dense_notes_with_delay (no notes at all with the wrong guard).
  Limit documented: up to 63 notes waiting for their start.
- libgen: lookahead ticks deferred when the buffer may be full (first
  call after start); static_assert MaxEvents >= GEN_TICK_MAX_EVENTS.
- libgen: Scale lane - on Major/Minor now the parallel key (the relative
  key had the same notes: no audible change); manual table updated.
- receiveMidi() and tick() run in the engine task (Engine::update), so
  the shared static buffers are safe.
- UI tests 61/61 (release, ASan), unit tests 8/8, STM32 builds.

### Open

- [ ] Hardware test (checklist above), then PRs into master.

## 2026-12-12: screensaver (performer 9fbb295)

- OLED burn-in protection: after an idle time with no key or encoder input
  the display goes dark but for a dim (level 3) tempo readout, with `>`
  while the clock runs, drifting around the screen. Pages are still drawn
  underneath (some advance their state in draw()); LEDs and playback are
  unaffected. It does not start while a key is held.
- Waking: the waking input is dropped, and so is all input until the keys
  pressed to wake it are released (pages never get a key up without its
  key down). External controllers (Launchpad etc.) do not wake it.
- Setting: new SYSTEM > PREFS tab (F2), Screensaver Off / 1 / 5 / 10 /
  30 / 60 min, default 10. Stored with the calibration (Settings version
  2; version 1 data loads with the default), persisted with SAVE in the
  context menu, now also offered on the PREFS tab.
- Python bindings: model.settings (screensaver), Environment.lcd(). Tests
  tests/ui/screensaver.py (9). UI tests 70/70 (release), unit tests 8/8;
  STM32 release builds (UPDATE.DAT 422,252 B, SHA-256 1b76a25d2942fabb...)
  and is flashed on the hardware with the ST-Link (application from
  0x08010000, verified OK).

### Open

- [x] Screensaver works on the hardware (2026-12-13).
- [x] SAVE of the setting kept across a power cycle (settings version 2
      in flash), 2026-12-13.

### 2026-12-13: flash restore

- Full flash restored from flash_before_bootloader_20261212_215622.bin
  (bootloader back to the pre-12-Dec one; calibration sector unchanged),
  then the screensaver application reflashed from 0x08010000, verified OK.
  The module's flash from before the restore is in
  ~/performer_flash_backup/flash_before_restore_20261213_122636.bin.
