# Gen tracks

Status: draft (2026-12-08), branch `feature/gen-track`, phase P3 (cycles,
step locks, retrigger, random lanes).
Simulator only, not yet tested on hardware. The open items are listed at
the end.

A Gen track does not play programmed steps. A small set of parameters
describes it: steps, pulses, division, a menu of notes, a style and so on.
It generates its notes live while the sequencer runs, so the next notes
follow every change. The generator is libgen (`src/libs/libgen`, MIT
licence), which the MIDIbox SEQ V4+ fork uses as well. Both instruments
play the same parameters the same way.

Each pattern of a Gen track has its own generator parameters, cycles and
step locks. The track settings (voices, outputs, MIDI) and the random lanes
apply to all patterns. Everything is saved with the project (project
version 34).

## Making a Gen track

1. Open the **Layout** page and press **F1 (MODE)**.
2. Set the track's mode to **Gen**, then press **F5 (COMMIT)**.
3. On the same page, assign gate and CV outputs to the track (**F3 GATE**,
   **F4 CV**). See [Outputs](#outputs) for the numbering.

The generator starts on the next bar, or at tick 0 after Start.

## Track page

| Row      | Values                         | Meaning |
|----------|--------------------------------|---------|
| Voices   | 1-8                            | Number of voices: gate and CV outputs that play the notes |
| Signals  | Pitch, Pitch+Vel               | CV signals per voice: pitch only, or pitch and velocity |
| MIDI Out | Off, MIDI 1-16, USB 1-16       | Sends the notes polyphonically to a MIDI port and channel as well. Shift + encoder jumps 16 (to the other port) |

### Voices

A new note takes a free voice: the one that was released longest ago. If
no voice is free, the note takes the oldest voice, unless that voice
started on the same tick. Notes that start together are handled lowest
first. With fewer voices than notes in a chord, the lowest notes play.

A note that takes a voice over ends the voice's old note. Its MIDI note-off
goes out first.

### Outputs

The numbering matches MIDI/CV tracks:

- **Gate outputs:** one per voice (`Gate1`..`GateN`, repeating after N).
- **CV outputs:** the pitch of all voices first (`V/Oct1`..`V/OctN`), then,
  with Signals = Pitch+Vel, their velocities (`Vel1`..`VelN`).
- **Pitch:** 1 V/octave, 0 V = C4 (MIDI note 60).
- **Velocity:** 0-5 V for velocity 0-127.

Example: 3 voices with Pitch+Vel, assigned to CV outputs 1-6, gives
V/Oct1, V/Oct2, V/Oct3, Vel1, Vel2, Vel3.

Mute closes the gates and sends no MIDI. On Stop and Reset, all notes are
released, including MIDI note-offs.

## Sequence page

The Sequence page edits the generator parameters of the selected pattern.
**F1-F5** select the sections RHYTHM, PITCH, VOICE, REPEAT and GROOVE;
**Shift + F1-F3** select STEPS, CYCLE and RANDOM (the footer shows these
names while Shift is held). Shift + encoder makes larger steps: octaves for
notes and Transpose, steps of 10 for wide ranges.

### Edit target

Edits normally change the pattern's own values. With a cycle slot (CYCLE
section) or a lock step (STEPS section) selected, the parameter rows show
and change the values of that slot or step instead:

- The header shows the target after the section name: `RHYTHM CY2` (cycle
  slot 2), `RHYTHM ST5` (the locks of step 5).
- A `*` before a value: the slot or step has its own value for it.
- Selecting the same slot or step again (or Off) goes back to the pattern's
  own values. Changing pattern or track does as well.

An edit of the pattern's own value moves the cycle and lock values of that
parameter by the same amount (e.g. Velocity 100 → 110 moves a cycle's 90 to
100). Changed note menus stay as they are.

### Step keys

What the 16 step keys do depends on the section:

- **CYCLE section:** the cycle slots (see [CYCLE](#shift--f2-cycle)).
- **RANDOM section:** the random lanes (see [RANDOM](#shift--f3-random)).
- **All other sections:** the steps of the pattern, by the **Step Keys**
  mode of the STEPS section:

| Mode   | Step key | LEDs |
|--------|----------|------|
| Pulse  | Toggles the pulse: removes a Euclidean pulse or one you added, or adds a pulse (or brings back a removed Euclidean one). Changing Steps, Pulses or Rotate afterwards keeps these edits | Green: pulse. Red: playhead (only when the pattern on the page is playing) |
| Lock   | Selects the step whose locks are edited; the same step again goes back to the pattern | Green: steps with locks. Yellow: the step edited |
| Retrig | Toggles a retrigger step | Green: retrigger step. Red: playhead |
| Clear  | Removes all locks of the step | Green: steps with locks |

Steps beyond the track's Steps stay dark. Tracks over 16 steps show their
steps in windows of 16 (1-16, 17-32, 33-48, 49-64): **Shift + Left/Right**
moves the window, and the Left/Right/Global LEDs show which one, as on note
tracks.

The LEDs show the pattern's own Pulses and Rotate. If those are routed, the
pulses that play can differ from the LEDs.

The context menu (Shift + Page) offers **INIT**, **COPY**, **PASTE**,
**DUPL** and **ROUTE** for the sequence.

### F1 RHYTHM

| Row      | Range | Meaning |
|----------|-------|---------|
| Steps    | 1-64 | Length of the rhythm |
| Pulses   | 0-Steps | Euclidean pulses spread over the steps |
| Rotate   | 0..Steps-1 | Shifts the pulses |
| Division | 1/1..1/64, 1/3..1/48, Free | Step length |
| Velocity | 1-127 | |
| Sustain  | 0-100 | Note length in % of the step |

### F2 PITCH

| Row        | Range | Meaning |
|------------|-------|---------|
| Notes      | 1-8 | Number of notes in the note menu |
| Note 1-8   | MIDI notes | The note menu. Unused notes show `-`. All notes play together on each pulse (a chord) unless Play = Mono |
| Scale      | Chrom, Major, Minor, Penta, Hiraj, Iwato, Tetra, User | |
| Root       | C..B | |
| Transpose  | ±24 | In scale steps |

### F3 VOICE

| Row         | Range | Meaning |
|-------------|-------|---------|
| Style       | Fixed, Ramp, Climb, RmpUD, ClmUD | How Voicing changes the chord from pulse to pulse. Fixed: always inverted by Voicing steps. Ramp: inversion 0, 1, .. Voicing, then again. Climb: the whole chord 0, 1, .. Voicing octaves up, then again. RmpUD/ClmUD: back and forth |
| Play        | Poly, Mono | Poly: the whole chord per pulse. Mono: one note per pulse (arpeggio) |
| Direction   | Up, Down | Mono: through the chord from the bottom or the top |
| Voicing     | ±16 | Inversion steps (Fixed, Ramp) or octaves (Climb) |
| Phrase      | Cad1-Cad4, Saw, Tri, Sine, Pulse | Shape added to the notes over the phrase. With Range 4: Cad1 I-iii-V-I, Cad2 I-IV-V-IV-I, Cad3 changes every half bar, Cad4 V-IV-iii-I |
| Range       | ±24 | Depth of the phrase in scale steps (0 = off) |
| Phrase Bars | 1-64 | Length of the phrase |

### F4 REPEAT

| Row     | Range | Meaning |
|---------|-------|---------|
| Repeats | 0-48, Inf | How often each pulse is played again (Inf: until the next pulse) |
| Time    | Divisions, Free | Interval between the repeats |
| Ramp    | ±64 | Velocity change per repeat |
| Pace    | ±100 | +: each interval longer (up to ×1.5), -: shorter (down to ×0.5) |
| Overlap | Choke, Tail | Choke: a new pulse stops the repeats of the last one. Tail: they go on (up to 4 chains) |

### F5 GROOVE

| Row         | Range | Meaning |
|-------------|-------|---------|
| Groove      | Beat, Funk, Clave, Shufl, Saw, Tri, Sine, Pulse | Velocity profile per step, or an LFO over Groove Bars |
| Accent      | ±100 % | How strongly the profile changes the velocity (negative inverts it) |
| Groove Bars | 1-64 | Length of the LFO profiles |
| Timing      | ±100 % | Moves every 2nd subdivision later (+) or earlier (-), up to half a subdivision |
| Timing Mult | x1, x2, x4 | Subdivision = division × 1, 2 or 4 |
| Delay       | ±96 ticks | Moves the whole track up to 1/4 note later or earlier |
| Probability | ±100 % | Negative: whole pulses (with their repeats) are left out. Positive: single notes are left out |
| Prob. Phase | 0-255 | Seed of the probability pattern; the same phase gives the same pattern every loop |

The track's swing (Project page) applies on top.

### Shift + F1 STEPS

| Row       | Values | Meaning |
|-----------|--------|---------|
| Step Keys | Pulse, Lock, Retrig, Clear | What the step keys do (see [Step keys](#step-keys)) |
| Lock Step | Off, 1-64 | The step whose locks are edited (also with the step keys in mode Lock) |

**Step locks** are values that apply from a step until the next step,
including the repeats that start on it. Up to 64 locks per pattern (all
steps together). Lockable: Velocity, Sustain, Scale, Root, Transpose,
Style, Play/Direction/Overlap, Voicing, Repeats, Time, Ramp, Pace, Range,
Accent, Probability and the note menu (as a whole). Not lockable: Steps,
Pulses, Rotate, Division, Phrase and Phrase Bars, Groove and Groove Bars,
Timing, Timing Mult, Delay, Prob. Phase. Editing one of these with a lock
step selected shows "CAN'T BE LOCKED TO A STEP".

A **retrigger step** starts the style, the phrase, the groove and the
random rate lanes again from that step.

### Shift + F2 CYCLE

A pattern can play up to 16 variations (cycles), one per loop: cycle 1 on
the first loop, cycle 2 on the second, and so on, then again from 1.

| Row        | Values | Meaning |
|------------|--------|---------|
| Cycles     | 1-16 | Number of cycles (default 4; they are all the same until edited) |
| Edit Cycle | Off, 1-16 | The slot whose values are edited (see [Edit target](#edit-target)) |
| Step Keys  | Edit, Mute, Clear, Copy | What the step keys do with the slots |

Step keys 1-16 are the slots:

- **Edit:** selects the slot to edit; the same key again goes back to the
  pattern.
- **Mute:** the slot plays nothing (toggles).
- **Clear:** the slot plays the pattern's own values again.
- **Copy:** press the source slot, then the destination.

LEDs: green = slot plays, red = playing now, yellow = the slot edited (or
the copy source), dark = muted or beyond Cycles.

All slots share a pool of 48 changed values. When it is full, the page
shows "NO ROOM FOR MORE CYCLE VALUES". Pulses added by hand and the user
scale are the same in all cycles.

### Shift + F3 RANDOM

Random lanes change parameters while the track plays. Each of the 14
targets has a lane of 16 random values. The lanes belong to the track: all
patterns of the track share them (on the SEQ V4+ they are per pattern).

| Row       | Values | Meaning |
|-----------|--------|---------|
| Lane      | Steps, Pulse, Cycl., Div., Vel., Pitch, Scale (per loop); Sus., Rpts., Time, Voic., Range, Acc., Tim. (per Rate) | The lane shown and edited. "(loop)": moves one value per loop of the track, "(rate)": one value per Rate division |
| Amount    | ±100 | How much the lane changes its target (0 = off). The sign selects the behaviour (table below) |
| Phase     | 0-15 | Start position in the lane |
| Slew      | 0-100 % | Glides between the lane values |
| Evolution | 0-100 % | Chance that a lane value is replaced while playing (all lanes) |
| Rate      | 1/1..1/48 | How fast the rate lanes move (all lanes) |

Step keys 1-14 select the lane, step key 16 makes new values for all lanes.
LEDs: green = lane in use (Amount ≠ 0), red = the lane selected.

What the lanes do, by sign of the Amount:

| Lane | - | + |
|------|---|---|
| Steps | fewer steps | more steps |
| Pulse | fewer pulses | more pulses |
| Cycl. | chance to repeat the cycle | chance to skip the next one |
| Div. | chance straight ↔ triplet | chance ×2 or /2 |
| Vel. | lower velocity, all notes of a pulse equally | lower velocity, each note on its own |
| Pitch | ±7 scale steps, all notes of a pulse equally | ±7 scale steps, each note on its own |
| Scale | chance of the relative major/minor | chance of the root a fifth up/down |
| Sus. | shorter notes, all notes of a pulse equally | shorter notes, each note on its own |
| Rpts. | fewer repeats | more repeats |
| Time | repeat time, like Div. | repeat time, like Div. |
| Voic. | chance of another style | voicing ±8 |
| Range | ±7 scale steps (per rate), all notes of a pulse equally | ±7 scale steps (per rate), each note on its own |
| Acc. | velocity ±64, all notes of a pulse equally | velocity ±64, each note on its own |
| Tim. | later notes (up to 1/32), all notes of a pulse equally | later notes (up to 1/32), each note on its own |

## Routing

Rows with a routing target show a route marker when routed. A routed value
replaces the pattern's value at playback for the whole track (all
patterns). The page shows the routed value, and the row can't be edited
until the route is removed. To create a route, select the row and choose
**ROUTE** in the context menu.

| Target          | Parameter   | Range |
|-----------------|-------------|-------|
| Transpose       | Transpose   | Clamped to ±24 scale steps |
| Rotate          | Rotate      | -64..64, wraps around the steps |
| Gen Pulses      | Pulses      | 0-64 (at most Steps) |
| Gen Velocity    | Velocity    | 1-127 |
| Gen Sustain     | Sustain     | 0-100 |
| Gen Voicing     | Voicing     | ±16 |
| Gen Repeats     | Repeats     | 0-48 |
| Gen Range       | Range       | ±24 |
| Gen Accent      | Accent      | ±100 |
| Gen Prob.       | Probability | ±100 |

Cycle values and step locks apply after the routing: a slot or step with
its own value for a routed parameter plays its own value.

## Not yet / open

- **Hardware:** not yet tested. MIDI timing with 8 voices and the CPU load
  are still to measure.
- **Routed Pulses/Rotate:** the step LEDs don't show them yet.
- **Clearing pulses:** there is no command yet to remove all pulses added
  by hand at once (Init clears the whole sequence).
- **Free divisions:** the length of Free (Division and repeat Time) can't
  be edited yet.
- **Later phases:** Gen CC and Gen FX tracks (P4). The SEQ V4+ already
  has them.
- **Random lanes per track:** unlike the SEQ V4+, where each pattern has
  its own; a pattern change keeps the lanes.
- **Pitch editing:** no keyboard entry of notes and no harmony control yet.
  Notes are set one by one in the Pitch section.
- **Older firmware:** it does not know track mode Gen or project version 34,
  so don't load such projects on it. Projects from the P1/P2 builds
  (versions 32/33) load with 4 empty cycles, no locks and no random lanes.
