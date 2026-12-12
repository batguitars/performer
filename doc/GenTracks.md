# Gen tracks

Status: draft (2026-12-08), branch `feature/gen-track`: track types Note,
CC and FX, cycles, step locks, random lanes, CC step locks, keyboard and
user scale. Tested in the simulator only; the hardware test is next. The
open items are listed at the end.

A Gen track does not play programmed steps. A small set of parameters
describes it: steps, pulses, division, a menu of notes, a style and so on.
It generates its notes live while the sequencer runs, so the next notes
follow every change. The generator is libgen (`src/libs/libgen`, MIT
licence), which the MIDIbox SEQ V4+ fork uses as well. Both instruments
play the same parameters the same way.

A Gen track has one of three types:

- **Note:** plays the note menu (default).
- **CC:** sends 14 controller knobs as MIDI CCs and on the CV outputs (see
  [CC tracks](#cc-tracks)).
- **FX:** plays the notes held on a MIDI input instead of the note menu
  (see [FX tracks](#fx-tracks)).

Each pattern of a Gen track has its own generator parameters, cycles and
step locks. The track settings (type, voices, outputs, MIDI, FX input),
the random lanes and the CC knobs apply to all patterns. Everything is
saved with the project (project version 35).

## Making a Gen track

1. Open the **Layout** page and press **F1 (MODE)**.
2. Set the track's mode to **Gen**, then press **F5 (COMMIT)**.
3. On the same page, assign gate and CV outputs to the track (**F3 GATE**,
   **F4 CV**). See [Outputs](#outputs) for the numbering.

The generator starts on the next bar, or at tick 0 after Start.

## Track page

| Row          | Values                         | Meaning |
|--------------|--------------------------------|---------|
| Type         | Note, CC, FX                   | What the track plays (see above). Changing it ends the notes playing; the new type starts from the beginning |
| Voices       | 1-8                            | Number of voices: gate and CV outputs that play the notes (Note, FX) |
| Signals      | Pitch, Pitch+Vel               | CV signals per voice: pitch only, or pitch and velocity (Note, FX) |
| MIDI Out     | Off, MIDI 1-16, USB 1-16       | Sends the notes polyphonically (or the CCs) to a MIDI port and channel as well. Shift + encoder jumps 16 (to the other port) |
| MIDI In (FX) | port, Omni or channel 1-16     | FX: where the notes come from |
| Hold (FX)    | Off, On                        | FX: the chord stays after the keys are released, until a new key is pressed with all keys up |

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

Two actions on Shift + F4/F5:

- **Shift + F4 JUMP:** random start ("glitch", like CLEAR on the T-1): the
  next step is a random one, the Length (CYCLE section) counts from there,
  running repeats stop.
- **Shift + F5 NEW PROB:** a new random Prob. Phase, so other notes are left
  out (in the edit target: with a cycle slot selected, the slot's phase).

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
- **PITCH section:** a keyboard (see [PITCH](#f2-pitch)).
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

The LEDs show the pulses that play: with routed Pulses or Rotate, the
routed ones.

The context menu (Shift + Page) offers **INIT**, **COPY**, **PASTE**,
**DUPL** and **ROUTE** for the sequence. Copy, paste and duplicate take
the whole sequence: generator parameters, cycles, step locks and retrigger
steps. So does the pattern copy and paste of the Pattern page.

### F1 RHYTHM

| Row      | Range | Meaning |
|----------|-------|---------|
| Steps    | 1-64 | Length of the rhythm |
| Pulses   | 0-Steps | Euclidean pulses spread over the steps |
| Rotate   | 0..Steps-1 | Shifts the pulses |
| Division | 1/1..1/64, 1/3..1/48, Free | Step length |
| Velocity | 1-127 | |
| Sustain  | 0-100 | Gate length: 0 = shortest, 25 = half a step (default), 50 = one step, 100 = 16 steps. From about 50 up, mono notes overlap the next pulse, so the gate jack stays high |
| Free Div. | 1-384 ticks | Step length when Division = Free, in ticks of 1/96 quarter note (24 = 1/16; the note value is shown when it is one). In brackets while Division isn't Free. Shift + encoder: steps of 24. The same in all cycles and steps |

### F2 PITCH

| Row        | Range | Meaning |
|------------|-------|---------|
| Notes      | 1-8 | Number of notes in the note menu. A new note starts an octave above the highest one (below the lowest near the top); notes removed by a smaller count come back |
| Note 1-8   | MIDI notes | The note menu. Unused notes show `-`. All notes play together on each pulse (a chord) unless Play = Mono |
| Scale      | Chrom, Major, Minor, Penta, Hiraj, Iwato, Tetra, User | |
| Root       | C..B | |
| Transpose  | ±24 | In scale steps |
| Harmony    | turn | Each turn moves one note of the chord one scale step up (right) or down (left), to a scale note not in the menu yet: the note with the smallest move, ties in turn. Turning back moves another note (no undo) |
| Keyboard   | C-1..C9 octaves | The octave of the step key keyboard |
| Keys Edit  | Note Menu, User Scale | What the step key keyboard edits |

**Keyboard:** in the PITCH section, step keys 1-12 are one octave (C to B,
of the Keyboard row; C4-B4 at first): a key adds its note to the note menu,
or removes it. Step keys 15/16 move the keyboard an octave down/up. LEDs:
green = the note is in the menu, red = keys 15/16 (while the octave can
move). The menu keeps at least 1 and at most 8 notes. In a cycle slot or a
lock step the keys change the slot's or step's menu. FX tracks: the LEDs
show the notes held, the keys do nothing.

**User scale:** with Keys Edit = User Scale, step keys 1-12 are the 12
semitones from the root (key 1 = the root, key 2 = a semitone above, ...):
a key takes the note out of the scale or puts it back, and selects Scale =
User. LEDs: green = in the scale; key 1 (yellow) is the root, which always
stays. The user scale is the same in all cycles and steps (all 12 notes at
first, like Chrom).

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
| Free Time | 1-384 ticks | Interval when Time = Free, like Free Div. |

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
| Hand Pulses | None, +a -r | Pulses added (+) and Euclidean pulses removed (-) by hand. Turning the encoder in edit mode clears them all: the pattern plays its Euclidean pulses again |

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
| Length     | Off, 1/16 bar .. 1/2 bar, 1-64 bars | The pattern starts again from step 1 after this time, also in the middle of its steps (16 steps with Length 1/4 bar play steps 1-4; 5 steps with Length 1 bar give a polymeter that restarts every bar). Each restart is a loop: the next cycle plays. Shift + encoder: steps of 4 |

Step keys 1-16 are the slots:

- **Edit:** selects the slot to edit; the same key again goes back to the
  pattern.
- **Mute:** the slot plays nothing (toggles).
- **Clear:** the slot plays the pattern's own values again.
- **Copy:** press the source slot, then the destination.

LEDs: green = slot plays, red = playing now, yellow = the slot edited (or
the copy source), dark = muted or beyond Cycles.

All slots share a pool of 48 changed values. When it is full, the page
shows "NO ROOM FOR MORE CYCLE VALUES". Pulses added by hand, the user
scale and the Length are the same in all cycles.

### Shift + F3 RANDOM

Random lanes change parameters while the track plays. Each of the 14
targets has a lane of 16 random values. The lanes belong to the track: all
patterns of the track share them (on the SEQ V4+ they are per pattern).

| Row       | Values | Meaning |
|-----------|--------|---------|
| Lane      | Steps, Pulse, Cycl., Div., Vel., Pitch, Scale (per loop); Sus., Rpts., Time, Voic., Range, Acc., Tim., Chan. (per Rate) | The lane shown and edited. "(loop)": moves one value per loop of the track, "(rate)": one value per Rate division |
| Amount    | ±100 | How much the lane changes its target (0 = off). The sign selects the behaviour (table below) |
| Phase     | 0-15 | Start position in the lane |
| Slew      | 0-100 % | Glides between the lane values |
| Evolution | 0-100 % | Chance that a lane value is replaced while playing (all lanes) |
| Rate      | 1/1..1/48 | How fast the rate lanes move (all lanes) |
| Lock      | Off, On | On: the lane keeps its values (no evolution; step key 16 doesn't change them) |

Step keys 1-15 select the lane, step key 16 makes new values for all lanes
(not for locked ones).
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
| Scale | chance of the parallel major/minor (same root; other scales: as +) | chance of the root a fifth up/down |
| Sus. | shorter notes, all notes of a pulse equally | shorter notes, each note on its own |
| Rpts. | fewer repeats | more repeats |
| Time | repeat time, like Div. | repeat time, like Div. |
| Voic. | chance of another style | voicing ±8 |
| Range | ±7 scale steps (per rate), all notes of a pulse equally | ±7 scale steps (per rate), each note on its own |
| Acc. | velocity ±64, all notes of a pulse equally | velocity ±64, each note on its own |
| Tim. | later notes (up to 1/32), all notes of a pulse equally | later notes (up to 1/32), each note on its own |
| Chan. | MIDI channel, all notes of a pulse on one | MIDI channel, each note on its own |

The note lanes (Vel., Pitch, Sus., Range, Acc., Tim.) change the repeats of
a pulse as well, so the repeats sound like their pulse.

Chan. (step key 15) spreads the MIDI notes over channels: the channel of
the track's MIDI output and the next ones; |Amount| sets how many (25 = 4
channels, 100 = all 16; after channel 16 it wraps to 1). Repeats stay on
the channel of their pulse, FX pass-through keys use the lane too, a note
off always goes to its note's channel. Slew has no effect on this lane.
MIDI output only: the CV/Gate voices don't change. With + (each note on
its own) the track needs a voice per chord note (Voices on the track
page), as only that many notes play. Projects saved before the channel lane
load with the lane off.

## CC tracks

With Type = CC the track sends 14 knobs instead of notes. Each knob has a
CC number (default 70-83), a value (default 64), a preset flag and a random
lane. The track sends:

- the **preset** knobs once when it starts,
- a knob whose **random lane** moves it (only changed values),
- a knob **at once when you edit its value**, also when stopped.

CCs go to the MIDI Out port and channel; nothing is sent while the track is
muted or MIDI Out is Off.

**CV outputs:** knob 1-14 are also CV outputs 1-14 of the track (0-5 V for
0-127, including the lane movement; `Knob1`..`Knob14` in the Layout page).
They keep following the knobs while muted. Gate outputs stay low.

The Sequence page shows the knobs (header `CC KNOBS`):

| Section   | Rows | Meaning |
|-----------|------|---------|
| F1 VALUE  | Knob 1-14 | The value (0-127); `P` marks a preset knob |
| F2 CC#    | Knob 1-14 | The CC number (0-127) |
| F3 PRESET | Knob 1-14 | Off/On: sent when the track starts |
| F4 RANDOM | Knob 1-14 | Random amount ±100 (0 = off; negative inverts the lane) |
| F5 LANE   | Knob, Phase, Slew, Evolution, Rate | The lane of one knob: Phase 0-15, Slew 0-100 %; Evolution 0-100 % and Rate (1/1..1/48) for all knobs |

Step keys 1-14 toggle the preset flag of a knob, step key 16 sends the
presets now. LEDs: green = preset, red = the knob selected.

### Shift + F1 STEPS: step locks

A CC track runs through the steps of its pattern and can lock knob values
to steps (per pattern).

| Row         | Values | Meaning |
|-------------|--------|---------|
| Steps       | 1-64 | Steps of the pattern (16 by default) |
| Division    | 1/1..1/48 | Length of a step (1/16 by default) |
| Lock Step   | Off, 1-Steps | The step whose knob values are edited |
| Knob 1-14   | -, 0-127 | The value locked to that step; `-`: the knob's own value plays |

The step keys select the step (the same key again: off; header e.g.
`STEPS ST3`); **Shift + step key** clears the locks of that step. Tracks
over 16 steps: Shift + Left/Right moves the 16 steps shown. The first turn
of a knob row starts from the knob's own value; turning below 0 removes the
lock. On a locked step the knob sends the locked value (its random lane
moves around it), afterwards its own value again; the CV output follows.
LEDs: green = steps with locks, red = the step edited or playing.

The locks share the pool of 64 locks of the pattern with the note step
locks: a pattern that still has note locks (from before the type change)
takes no CC locks ("STEPS HAVE NOTE LOCKS") until those steps are cleared
with Shift + step key, and the other way round.

Unlike the SEQ V4+ (per pattern), the knobs belong to the track: all
patterns share them.

## FX tracks

With Type = FX the notes held on **MIDI In (FX)** replace the note menu:
rhythm, style, voicing, phrase, repeats, groove, cycles, locks and random
lanes work as usual on the played chord (sorted, up to 8 notes). Without
notes the track plays nothing, but keeps its position. The PITCH section
shows the held notes (`Notes` = `MIDI n`) instead of the note menu; they
can't be edited there.

The track takes the notes it receives, like a MIDI/CV track: they still
reach the other tracks, but not MIDI monitoring and recording.

Changing the Type or MIDI In (FX) forgets the held notes, also with Hold:
keys released meanwhile aren't seen. Press the chord again afterwards.

### Pass-through (Pulses 0)

With **Pulses 0** (and no pulses added with the step keys) the track plays
each key itself instead of a chord in a rhythm:

- The key's note starts at once and ends when the key is released (gate
  and CV of a voice, and MIDI Out).
- Each key starts its own repeats (REPEAT: Repeats, Time, Ramp, Pace),
  like the repeats of a pulse. GROOVE Delay moves the repeats later (never
  earlier).
- **Overlap Choke:** a new chord (a key pressed with no other key held)
  stops the running repeats; keys added to a held chord keep the others.
  **Tail:** all go on. Up to 4 keys have repeats at a time; a 5th replaces
  the oldest. Repeats Inf: until the next chord.
- Scale, Root and Transpose move the keys (Scale Chromatic and Transpose 0
  leave them unchanged). Accent changes the played velocity; Ramp,
  Probability, cycle mutes, step locks and the random lanes work as usual
  (the playhead keeps running over the steps).
- Not used: Style, Voicing, Phrase, Harmony, Hold.
- Only while the sequencer runs. Stop ends all notes.

## Routing

Rows with a routing target show a route marker when routed. A routed value
replaces the pattern's value at playback for the whole track (all
patterns). The page shows the routed value, and the row can't be edited
until the route is removed. To create a route, select the row and choose
**ROUTE** in the context menu. On CC tracks the knobs have no routing
targets: ROUTE is off there.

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
  are still to measure (an estimate from the libgen benchmark: a few
  percent of the CPU for busy tracks; the MIDI port is the limit first).
- **Notes waiting for their start:** a track holds up to 63 notes that
  are generated but not started yet (a positive Delay or Timing keeps them
  waiting). Very dense patterns with a long Delay, e.g. 8-note chords at
  1/32 or faster with Delay above 1/8, drop the notes beyond that.
- **CC tracks:** no cycles for the knobs (as on the SEQ V4+).
- **FX pass-through:** only while running; the keys' repeats are timed
  from the generator tick before the key (up to 1/96 of a quarter note
  early).
- **Random lanes per track:** unlike the SEQ V4+, where each pattern has
  its own; a pattern change keeps the lanes.
- **Older firmware:** it does not know track mode Gen or project version 35,
  so don't load such projects on it. Projects from earlier builds of this
  branch (versions 32-34) load with what they lack at its defaults: 4 empty
  cycles, no locks, no random lanes, type Note, default knobs.
