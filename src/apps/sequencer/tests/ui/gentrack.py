from testframework.controller import buttonMap
import testframework as tf
from testsim import sequencer, core

TrackMode = sequencer.Track.TrackMode
GenSequence = sequencer.GenSequence

# libgen parameter IDs (gen_param_t)
P_STEPS = 0
P_PULSES = 1
P_DIVISION = 3
P_FLAGS = 10
P_SUSTAIN = 5
R_VELOCITY = 4
P_VELOCITY = 4
P_NUM_PITCHES = 27
P_PITCH0 = 28

DIV_1_16 = 4


class GenTrackTest(tf.UiTest):

    def genTrack(self, index=0):
        p = self.env.sequencer.model.project
        p.setTrackMode(index, TrackMode.Gen)
        self.controller.wait(50)
        track = p.tracks[index]
        self.assertEqual(track.trackMode, TrackMode.Gen)
        return track

    def countGates(self, trackIndex, ms):
        """runs ms milliseconds, returns rising gate edges and the CVs at them"""
        engine = self.env.sequencer.engine
        edges = 0
        cvs = []
        last = engine.gateOutput(trackIndex)
        for _ in range(ms // 5):
            self.controller.wait(5)
            gate = engine.gateOutput(trackIndex)
            if gate and not last:
                edges += 1
                cvs.append(round(engine.cvOutput(trackIndex) * 12))
            last = gate
        return edges, cvs

    def test_params(self):
        seq = self.genTrack().genTrack.sequences[0]
        self.assertEqual(GenSequence.paramName(P_STEPS), "Steps")
        self.assertEqual(seq.param(P_STEPS), 16)
        self.assertEqual(seq.param(P_PULSES), 0)
        self.assertEqual(seq.printParam(P_DIVISION), "1/16")
        self.assertEqual(seq.printParam(P_PITCH0), "C4")
        seq.setParam(P_PULSES, 99)  # clamped to the steps
        self.assertEqual(seq.param(P_PULSES), 16)

    def test_play(self):
        seq = self.genTrack().genTrack.sequences[0]
        seq.setParam(P_PULSES, 4)
        seq.setParam(P_DIVISION, DIV_1_16)
        c = self.controller
        engine = self.env.sequencer.engine

        # 120 BPM: 16 steps of 1/16 = 2 s, 4 pulses -> 8 notes in 4 s
        c.press("play")
        edges, cvs = self.countGates(0, 4000)
        notes = engine.genNoteCount(0)  # stop resets the engine
        c.press("play")
        c.wait(100)
        self.assertIn(edges, (8, 9), "gates")
        self.assertIn(notes, (8, 9), "generated notes")
        self.assertTrue(all(cv == 0 for cv in cvs), "C4 = 0 V: %s" % cvs)

    def test_chord_lowest_note(self):
        seq = self.genTrack().genTrack.sequences[0]
        seq.setParam(P_PULSES, 4)
        seq.setParam(P_NUM_PITCHES, 3)
        seq.setParam(P_PITCH0 + 0, 64)
        seq.setParam(P_PITCH0 + 1, 67)
        seq.setParam(P_PITCH0 + 2, 71)
        self.assertEqual(seq.printParam(P_PITCH0 + 1), "G4")
        c = self.controller
        c.press("play")
        edges, cvs = self.countGates(0, 2100)
        c.press("play")
        self.assertGreaterEqual(edges, 4)
        self.assertTrue(all(cv == 4 for cv in cvs), "mono = lowest note E4: %s" % cvs)

    def test_mute(self):
        seq = self.genTrack().genTrack.sequences[0]
        seq.setParam(P_PULSES, 8)
        p = self.env.sequencer.model.project
        c = self.controller
        p.playState.muteTrack(0)
        c.press("play")
        edges, _ = self.countGates(0, 1000)
        notes = self.env.sequencer.engine.genNoteCount(0)
        c.press("play")
        self.assertEqual(edges, 0, "muted")
        self.assertGreater(notes, 0, "generator keeps running")

    def test_save_load(self):
        track = self.genTrack()
        seq = track.genTrack.sequences[3]
        seq.setParam(P_STEPS, 13)
        seq.setParam(P_PULSES, 5)
        seq.setParam(P_NUM_PITCHES, 2)
        seq.setParam(P_PITCH0 + 1, 72)
        data = track.writeBytes()
        track.genTrack.clear()
        self.assertEqual(seq.param(P_STEPS), 16)
        self.assertTrue(track.readBytes(data), "all bytes read")
        self.assertEqual(track.trackMode, TrackMode.Gen)
        seq = track.genTrack.sequences[3]
        self.assertEqual(seq.param(P_STEPS), 13)
        self.assertEqual(seq.param(P_PULSES), 5)
        self.assertEqual(seq.param(P_NUM_PITCHES), 2)
        self.assertEqual(seq.param(P_PITCH0 + 1), 72)
        self.assertEqual(track.genTrack.sequences[0].param(P_STEPS), 16)

    def test_long_sustain_full_chords(self):
        # 8 voices, 8-note chords on 16 pulses: with Sustain 100 (notes a
        # bar long, every voice taken again by the next pulse) all notes
        # play, as with Sustain 25 (was: stale note offs filled the queue)
        gen = self.genTrack().genTrack
        gen.setMidiOutput(True, 0)
        gen.voices = 8
        seq = gen.sequences[0]
        seq.setParam(P_PULSES, 16)
        seq.setParam(P_NUM_PITCHES, 8)
        for i in range(8):
            seq.setParam(P_PITCH0 + i, 48 + 3 * i)
        counts = []
        for sustain in (25, 100):
            seq.setParam(P_SUSTAIN, sustain)
            self.env.takeMidiOutput()
            self.controller.press("play")
            self.controller.wait(4000)
            self.controller.press("play")
            self.controller.wait(200)
            msgs = self.env.takeMidiOutput()
            ons = sum(1 for m in msgs if (m[1] & 0xf0) == 0x90 and m[3] > 0)
            offs = sum(1 for m in msgs if (m[1] & 0xf0) == 0x80 or ((m[1] & 0xf0) == 0x90 and m[3] == 0))
            self.assertEqual(ons, offs, "every note ends")
            counts.append(ons)
        self.assertGreater(counts[0], 240)
        self.assertEqual(counts[1], counts[0], "Sustain 100 plays all notes")

    def test_dense_notes_with_delay(self):
        # 64 pulses at 1/64 with 8-note chords and Delay +48: more notes wait
        # for their start than the queue holds; the extra ones are dropped,
        # the rest plays (a full queue once looked empty: no notes at all)
        gen = self.genTrack().genTrack
        gen.setMidiOutput(True, 0)
        gen.voices = 8
        seq = gen.sequences[0]
        seq.setParam(P_STEPS, 64)
        seq.setParam(P_PULSES, 64)
        seq.setParam(P_DIVISION, 6)  # 1/64
        seq.setParam(P_NUM_PITCHES, 8)
        for i in range(8):
            seq.setParam(P_PITCH0 + i, 48 + 3 * i)
        seq.setParam(24, 48)  # Delay
        self.env.takeMidiOutput()
        self.controller.press("play")
        self.controller.wait(2000)
        self.controller.press("play")
        self.controller.wait(300)
        msgs = self.env.takeMidiOutput()
        ons = sum(1 for m in msgs if (m[1] & 0xf0) == 0x90 and m[3] > 0)
        offs = sum(1 for m in msgs if (m[1] & 0xf0) == 0x80 or ((m[1] & 0xf0) == 0x90 and m[3] == 0))
        self.assertGreater(ons, 300)
        self.assertEqual(ons, offs)

    def test_load_random_lanes_v1(self):
        # a project from before the channel lane: the random block has 14
        # lanes (286 bytes, version 1); the lanes load, the new one is off
        track = self.genTrack()
        gen = track.genTrack
        gen.setRandomAmount(5, -37)   # Pitch
        gen.randomEvolution = 42
        data = bytes(track.writeBytes())
        new_size, old_size = 306, 286
        i = data.find(bytes([new_size & 0xff, new_size >> 8, 2]))
        self.assertGreaterEqual(i, 0, "random block found")
        block = bytearray(data[i + 2:i + 2 + new_size])
        block[0] = 1                  # version 1
        old = bytes([old_size & 0xff, old_size >> 8]) + bytes(block[:old_size])
        data_v1 = data[:i] + old + data[i + 2 + new_size:]
        gen.setRandomAmount(5, 0)
        gen.randomEvolution = 0
        self.assertTrue(track.readBytes(data_v1), "all bytes read")
        gen = track.genTrack
        self.assertEqual(gen.randomAmount(5), -37)
        self.assertEqual(gen.randomEvolution, 42)
        self.assertEqual(gen.randomAmount(14), 0, "channel lane off")

    def test_sequence_page_sections(self):
        seq = self.genTrack().genTrack.sequences[0]
        c = self.controller
        c.selectPage("sequence").wait(100)
        # Rhythm section, first row: steps +1
        c.encoder().right().encoder().wait()
        self.assertEqual(seq.param(P_STEPS), 17)
        # next row: pulses +2
        c.right().encoder().right().right().encoder().wait()
        self.assertEqual(seq.param(P_PULSES), 2)
        # F2: Pitch section, first row: number of notes +1
        c.press("f2").wait()
        c.encoder().right().encoder().wait()
        self.assertEqual(seq.param(P_NUM_PITCHES), 2)
        # F3: Voice section, second row: Poly -> Mono (flags bit 0)
        c.press("f3").wait()
        c.right().encoder().right().encoder().wait()
        self.assertEqual(seq.param(P_FLAGS) & 1, 1)

    def test_track_page_settings(self):
        track = self.genTrack()
        gen = track.genTrack
        c = self.controller
        c.selectPage("track").wait(100)
        # voices +2, signals -> Pitch+Vel, MIDI out -> MIDI channel 2
        c.right().wait()  # row 1 is Type
        c.encoder().right().right().encoder().wait()
        c.right().encoder().right().encoder().wait()
        c.right().encoder().right().right().encoder().wait()
        self.assertEqual(gen.voices, 3)
        self.assertEqual(gen.voiceConfig, sequencer.GenTrack.VoiceConfig.PitchVelocity)
        self.assertTrue(gen.midiOutputEnabled)
        self.assertEqual(gen.midiOutputChannel, 1)
        self.assertEqual(gen.cvOutputName(0), "V/Oct1")
        self.assertEqual(gen.cvOutputName(3), "Vel1")
        # saved with the track
        data = track.writeBytes()
        gen.clear()
        self.assertEqual(gen.voices, 1)
        self.assertTrue(track.readBytes(data))
        self.assertEqual(track.genTrack.voices, 3)
        self.assertTrue(track.genTrack.midiOutputEnabled)

    def chordTrack(self, notes, voices):
        track = self.genTrack()
        gen = track.genTrack
        gen.voices = voices
        seq = gen.sequences[0]
        seq.setParam(P_PULSES, 4)
        seq.setParam(P_NUM_PITCHES, len(notes))
        for i, n in enumerate(notes):
            seq.setParam(P_PITCH0 + i, n)
        # gate/CV outputs 1-voices from track 1
        p = self.env.sequencer.model.project
        for i in range(voices):
            p.setGateOutputTrack(i, 0)
            p.setCvOutputTrack(i, 0)
        return gen

    def playUntilGate(self, ms=600):
        c = self.controller
        engine = self.env.sequencer.engine
        c.press("play")
        for _ in range(ms // 5):
            c.wait(5)
            if engine.gateOutput(0, 0):
                return True
        return False

    def test_poly_voices(self):
        self.chordTrack([60, 64, 67], 3)
        engine = self.env.sequencer.engine
        self.assertTrue(self.playUntilGate())
        notes = sorted(engine.genVoiceNote(0, v) for v in range(3))
        gates = [engine.gateOutput(0, v) for v in range(3)]
        cvs = sorted(round(engine.cvOutput(0, v) * 12) for v in range(3))
        self.controller.press("play")
        self.assertEqual(notes, [60, 64, 67])
        self.assertEqual(gates, [True, True, True])
        self.assertEqual(cvs, [0, 4, 7])

    def test_fewer_voices_than_notes(self):
        self.chordTrack([60, 64, 67, 71], 2)
        engine = self.env.sequencer.engine
        self.assertTrue(self.playUntilGate())
        notes = sorted(engine.genVoiceNote(0, v) for v in range(2))
        self.controller.press("play")
        self.assertEqual(notes, [60, 64], "lowest notes")

    def test_velocity_cv(self):
        gen = self.chordTrack([60, 67], 2)
        gen.voiceConfig = sequencer.GenTrack.VoiceConfig.PitchVelocity
        gen.sequences[0].setParam(P_VELOCITY, 127)
        engine = self.env.sequencer.engine
        self.assertTrue(self.playUntilGate())
        vel = [engine.cvOutput(0, 2), engine.cvOutput(0, 3)]
        self.controller.press("play")
        for v in vel:
            self.assertAlmostEqual(v, 5.0, places=2)

    def test_midi_output(self):
        gen = self.chordTrack([60, 64, 67], 3)
        gen.setMidiOutput(True, 2)  # MIDI channel 3
        gen.sequences[0].setParam(P_VELOCITY, 90)
        c = self.controller
        self.env.takeMidiOutput()
        c.press("play")
        c.wait(1100)
        c.press("play")  # stop: notes are released
        c.wait(100)
        msgs = [m for m in self.env.takeMidiOutput() if (m[1] & 0xe0) == 0x80]
        ons = [m for m in msgs if (m[1] & 0xf0) == 0x90 and m[3] > 0]
        offs = [m for m in msgs if (m[1] & 0xf0) == 0x80 or ((m[1] & 0xf0) == 0x90 and m[3] == 0)]
        self.assertGreaterEqual(len(ons), 6, "two chords or more")
        self.assertTrue(all((m[1] & 0x0f) == 2 for m in msgs), "channel 3")
        self.assertEqual(sorted(set(m[2] for m in ons)), [60, 64, 67])
        self.assertTrue(all(m[3] == 90 for m in ons), "velocity")
        self.assertEqual(len(ons), len(offs), "every note on has its note off")

    def test_mute_no_midi(self):
        gen = self.chordTrack([60], 1)
        gen.setMidiOutput(True, 0)
        self.env.sequencer.model.project.playState.muteTrack(0)
        c = self.controller
        self.env.takeMidiOutput()
        c.press("play")
        c.wait(800)
        c.press("play")
        c.wait(100)
        ons = [m for m in self.env.takeMidiOutput() if (m[1] & 0xf0) == 0x90 and m[3] > 0]
        self.assertEqual(ons, [])

    def test_routing(self):
        seq = self.genTrack().genTrack.sequences[0]
        seq.setParam(P_PULSES, 2)
        p = self.env.sequencer.model.project
        route = p.routing.routes[0]
        route.target = sequencer.Routing.Target.GenPulses
        route.tracks = 1
        route.source = sequencer.Routing.Source.CvIn1
        route.min = 0.125  # 8 of 0..64
        route.max = 0.125
        c = self.controller
        c.press("play")
        edges, _ = self.countGates(0, 2000)
        c.press("play")
        # the routed flags are static (they outlive this simulator): remove
        # the route so the routing engine clears them
        route.target = getattr(sequencer.Routing.Target, "None")
        c.wait(50)
        self.assertEqual(seq.param(P_PULSES), 2, "pattern value unchanged")
        self.assertIn(edges, (8, 9), "routed: 8 pulses per 2 s")

    def stepLed(self, step):
        # step 0-15 -> (red, green)
        return self.env.led(buttonMap["step%d" % (step + 1)])

    def test_step_leds(self):
        seq = self.genTrack().genTrack.sequences[0]
        seq.setParam(P_PULSES, 4)  # steps 1, 5, 9, 13
        c = self.controller
        c.selectPage("sequence").wait(100)
        greens = [self.stepLed(i)[1] for i in range(16)]
        self.assertEqual([i for i in range(16) if greens[i]], [i for i in range(16) if seq.isPulse(i)])
        self.assertEqual(sum(greens), 4)
        # steps longer than the track stay dark
        seq.setParam(P_STEPS, 8)
        c.wait(100)
        self.assertEqual(self.stepLed(12), (False, False))

    def test_step_keys_toggle_pulses(self):
        seq = self.genTrack().genTrack.sequences[0]
        seq.setParam(P_PULSES, 0)
        c = self.controller
        c.selectPage("sequence").wait(100)
        c.press("step3").press("step7").wait(100)
        self.assertEqual([i for i in range(16) if seq.isPulse(i)], [2, 6])
        self.assertTrue(self.stepLed(2)[1])
        c.press("step3").wait(100)
        self.assertEqual([i for i in range(16) if seq.isPulse(i)], [6])
        self.assertFalse(self.stepLed(2)[1])

    def test_step_page(self):
        seq = self.genTrack().genTrack.sequences[0]
        seq.setParam(P_STEPS, 32)
        seq.setParam(P_PULSES, 0)
        c = self.controller
        c.selectPage("sequence").wait(100)
        c.down("shift").wait(10).press("next").up("shift").wait(10)
        c.press("step1").wait(100)
        self.assertTrue(seq.isPulse(16), "second page: step 17")
        self.assertFalse(seq.isPulse(0))

    def test_playhead_led(self):
        seq = self.genTrack().genTrack.sequences[0]
        seq.setParam(P_PULSES, 0)
        c = self.controller
        c.selectPage("sequence").wait(100)
        c.press("play")
        seen = set()
        for _ in range(60):
            c.wait(20)
            seen |= set(i for i in range(16) if self.stepLed(i)[0])
        c.press("play")
        self.assertGreaterEqual(len(seen), 4, "the red playhead moves over the steps")

    # ---- P3: cycles, locks, retrigger, random lanes ----

    def noteOns(self, ms):
        """Plays for ms and returns the MIDI note ons [(note, velocity)]."""
        c = self.controller
        self.env.takeMidiOutput()
        c.press("play")
        c.wait(ms)
        c.press("play")
        c.wait(50)
        return [(m[2], m[3]) for m in self.env.takeMidiOutput() if (m[1] & 0xf0) == 0x90 and m[3] > 0]

    def midiTrack(self):
        gen = self.genTrack().genTrack
        gen.setMidiOutput(True, 0)
        seq = gen.sequences[0]
        seq.setParam(P_PULSES, 4)
        seq.setParam(P_VELOCITY, 100)
        return gen, seq

    def test_cycles_play(self):
        gen, seq = self.midiTrack()
        seq.numCycles = 2
        self.assertEqual(seq.setCycleParam(1, P_VELOCITY, 40), 0)
        self.assertEqual(seq.cycleParam(1, P_VELOCITY), 40)
        self.assertEqual(seq.param(P_VELOCITY), 100, "own value unchanged")
        # loop 1 (2 s at 120 BPM): 100, loop 2: 40
        vel = [v for _, v in self.noteOns(3900)]
        self.assertEqual(vel[:4], [100] * 4)
        self.assertEqual(vel[4:8], [40] * 4)

    def test_cycles_follow(self):
        gen, seq = self.midiTrack()
        seq.setCycleParam(1, P_VELOCITY, 90)
        seq.setParam(P_VELOCITY, 110)  # +10: the cycle value moves along
        self.assertEqual(seq.cycleParam(1, P_VELOCITY), 100)

    def test_cycle_mute(self):
        gen, seq = self.midiTrack()
        seq.numCycles = 2
        seq.setCycleMuted(1, True)
        self.assertEqual(len(self.noteOns(3900)), 4, "second loop muted")

    def test_step_lock_plays(self):
        gen, seq = self.midiTrack()
        self.assertEqual(seq.setLockParam(4, P_VELOCITY, 30), 0)
        self.assertEqual(seq.setLockParam(4, P_STEPS, 8), 2, "steps can't be locked")
        vel = [v for _, v in self.noteOns(1900)]
        self.assertEqual(vel[:4], [100, 30, 100, 100])

    def test_random_velocity_lane(self):
        gen, seq = self.midiTrack()
        seq.setParam(P_PULSES, 16)
        gen.setRandomAmount(R_VELOCITY, 100)
        gen.newRandomValues(1234)
        vel = set(v for _, v in self.noteOns(5900))
        self.assertGreater(len(vel), 1, "velocities vary from loop to loop")

    def test_save_load_p3(self):
        track = self.genTrack()
        gen = track.genTrack
        seq = gen.sequences[0]
        seq.numCycles = 3
        seq.setCycleParam(2, P_VELOCITY, 50)
        seq.setCycleMuted(1, True)
        seq.setLockParam(5, P_SUSTAIN, 20)
        seq.setRetrig(7, True)
        gen.setRandomAmount(R_VELOCITY, -40)
        data = track.writeBytes()
        gen.clear()
        self.assertTrue(track.readBytes(data))
        seq = track.genTrack.sequences[0]
        self.assertEqual(seq.numCycles, 3)
        self.assertEqual(seq.cycleParam(2, P_VELOCITY), 50)
        self.assertTrue(seq.cycleMuted(1))
        self.assertEqual(seq.lockParam(5, P_SUSTAIN), 20)
        self.assertTrue(seq.retrig(7))
        self.assertEqual(track.genTrack.randomAmount(R_VELOCITY), -40)

    def shiftF(self, n):
        c = self.controller
        c.down("shift").wait(10).press("f%d" % n).up("shift").wait(10)

    def test_ui_cycle_edit(self):
        seq = self.genTrack().genTrack.sequences[0]
        seq.setParam(P_PULSES, 4)
        c = self.controller
        c.selectPage("sequence").wait(100)
        self.shiftF(2)  # CYCLE
        c.press("step2").wait()  # edit slot 2
        c.press("f1").wait()     # RHYTHM, row Velocity (5th)
        for _ in range(4):
            c.right()
        c.encoder().left().left().encoder().wait()
        self.assertEqual(seq.cycleParam(1, P_VELOCITY), 98)
        self.assertEqual(seq.param(P_VELOCITY), 100)
        self.assertTrue(self.stepLed(0)[1], "green: rhythm keys show pulses again")

    def test_ui_cycle_keys(self):
        seq = self.genTrack().genTrack.sequences[0]
        c = self.controller
        c.selectPage("sequence").wait(100)
        self.shiftF(2)
        c.right().right().encoder().right().encoder().wait()  # Step Keys: Mute
        c.press("step3").wait(100)
        self.assertTrue(seq.cycleMuted(2))
        self.assertEqual(self.stepLed(2), (False, False), "muted slot dark")
        self.assertEqual(self.stepLed(1), (False, True))
        self.assertEqual(self.stepLed(4), (False, False), "only 4 slots")

    def test_ui_lock_and_retrig(self):
        seq = self.genTrack().genTrack.sequences[0]
        c = self.controller
        c.selectPage("sequence").wait(100)
        self.shiftF(1)  # STEPS, row Step Keys: Lock
        c.encoder().right().encoder().wait()
        c.press("step6").wait()
        c.press("f1").wait()
        for _ in range(5):
            c.right()   # Sustain
        c.encoder().left().encoder().wait()
        self.assertTrue(seq.hasLock(5, P_SUSTAIN))
        self.assertEqual(seq.lockParam(5, P_SUSTAIN), 24)  # default 25 - 1
        # Step Keys: Retrig
        self.shiftF(1)
        c.encoder().right().encoder().wait()
        c.press("step8").wait(100)
        self.assertTrue(seq.retrig(7))
        self.assertTrue(self.stepLed(7)[1])

    def test_ui_lock_not_lockable(self):
        seq = self.genTrack().genTrack.sequences[0]
        c = self.controller
        c.selectPage("sequence").wait(100)
        self.shiftF(1)
        c.encoder().right().encoder().wait()
        c.press("step2").wait()
        c.press("f1").wait()
        c.encoder().right().encoder().wait()  # Steps: not lockable
        self.assertEqual(seq.param(P_STEPS), 16)
        self.assertFalse(seq.hasLock(1, P_STEPS))

    def test_ui_random(self):
        gen = self.genTrack().genTrack
        c = self.controller
        c.selectPage("sequence").wait(100)
        self.shiftF(3)  # RANDOM
        c.press("step1").wait()  # lane Steps
        c.right().encoder().right().right().right().encoder().wait()  # Amount +3
        self.assertEqual(gen.randomAmount(0), 3)
        self.assertEqual(self.stepLed(0), (True, True))

    def test_random_channel_lane(self):
        # step key 15: the channel lane; +100 spreads the notes over the MIDI
        # channels after the track's, each note off on its note's channel
        gen = self.genTrack().genTrack
        gen.setMidiOutput(True, 0)
        gen.voices = 3  # a voice per chord note
        seq = gen.sequences[0]
        seq.setParam(P_PULSES, 16)
        seq.setParam(P_NUM_PITCHES, 3)
        for i, n in enumerate([60, 64, 67]):
            seq.setParam(P_PITCH0 + i, n)
        c = self.controller
        c.selectPage("sequence").wait(100)
        self.shiftF(3)  # RANDOM
        c.press("step15").wait()
        c.right().encoder().right().right().right().encoder().wait()  # Amount +3
        self.assertEqual(gen.randomAmount(14), 3, "step key 15 = lane 15 (Chan.)")
        self.assertEqual(self.stepLed(14), (True, True))
        gen.setRandomAmount(14, 100)
        self.env.takeMidiOutput()
        c.press("play")
        c.wait(2000)
        c.press("play")
        c.wait(100)
        msgs = self.env.takeMidiOutput()
        ons = [(m[1] & 0x0f, m[2]) for m in msgs if (m[1] & 0xf0) == 0x90 and m[3] > 0]
        offs = [(m[1] & 0x0f, m[2]) for m in msgs if (m[1] & 0xf0) == 0x80 or ((m[1] & 0xf0) == 0x90 and m[3] == 0)]
        self.assertGreater(len(ons), 30)
        self.assertGreaterEqual(len(set(ch for ch, _ in ons)), 8, "many channels")
        self.assertEqual(sorted(ons), sorted(offs), "each note off on its note's channel")
        gen.setRandomAmount(14, 0)
        self.env.takeMidiOutput()
        c.press("play")
        c.wait(1000)
        c.press("play")
        c.wait(100)
        chans = set(m[1] & 0x0f for m in self.env.takeMidiOutput() if (m[1] & 0xf0) in (0x80, 0x90))
        self.assertEqual(chans, {0}, "off: the track's channel only")

    # ---- P4: CC and FX tracks ----

    def ccTrack(self):
        track = self.genTrack()
        gen = track.genTrack
        gen.kind = sequencer.GenTrack.Kind.CC
        gen.setMidiOutput(True, 0)
        return gen

    def ccMessages(self):
        return [(m[2], m[3]) for m in self.env.takeMidiOutput() if (m[1] & 0xf0) == 0xb0]

    def test_cc_presets_and_lane(self):
        gen = self.ccTrack()
        gen.setKnobValue(0, 64)
        gen.setKnobPreset(0, True)
        gen.setKnobValue(1, 64)
        gen.setKnobAmount(1, 100)
        c = self.controller
        self.env.takeMidiOutput()
        c.press("play")
        c.wait(4000)
        c.press("play")
        c.wait(50)
        msgs = self.env.takeMidiOutput()
        cc = [(m[2], m[3]) for m in msgs if (m[1] & 0xf0) == 0xb0]
        self.assertEqual([v for n, v in cc if n == 70], [64], "preset once on start")
        self.assertGreater(len(set(v for n, v in cc if n == 71)), 1, "the lane moves knob 2")
        self.assertEqual([m for m in msgs if (m[1] & 0xf0) == 0x90], [], "no notes")
        self.assertEqual([n for n, _ in cc if n not in (70, 71)], [], "other knobs: nothing")

    def test_cc_cv_outputs(self):
        gen = self.ccTrack()
        gen.setKnobValue(2, 127)
        self.controller.wait(100)
        engine = self.env.sequencer.engine
        self.assertAlmostEqual(engine.cvOutput(0, 2), 5.0, places=2)
        self.assertAlmostEqual(engine.cvOutput(0, 0), 64 * 5 / 127, places=2)  # default 64
        self.assertFalse(engine.gateOutput(0, 0))
        self.assertEqual(gen.cvOutputName(2), "Knob3")

    def test_cc_page_edit_sends(self):
        gen = self.ccTrack()
        c = self.controller
        c.selectPage("sequence").wait(100)
        self.env.takeMidiOutput()
        c.encoder().right().right().right().encoder().wait(100)  # knob 1 +3
        self.assertEqual(gen.knobValue(0), 67)  # default 64
        self.assertEqual(self.ccMessages(), [(70, 65), (70, 66), (70, 67)], "sent at once, while stopped")

    def test_cc_context_route_off(self):
        # CC knobs have no routing target: ROUTE (F5) must not open the route
        # of the note list's row with the same number (Knob 2 = Pulses)
        gen = self.ccTrack()
        c = self.controller
        c.selectPage("sequence").wait(100)
        c.right().wait(50)  # Knob 2
        c.down("shift").down("page").wait(50)
        c.press("f5").wait(50)
        c.up("page").up("shift").wait(100)
        c.encoder().right().encoder().wait(100)  # still the knob page: knob 2 +1
        self.assertEqual(gen.knobValue(1), 65, "knob edited (no route page opened)")

    def test_cc_preset_keys(self):
        gen = self.ccTrack()
        gen.setKnobValue(4, 33)
        c = self.controller
        c.selectPage("sequence").wait(100)
        c.press("step5").wait(100)
        self.assertTrue(gen.knobPreset(4))
        self.assertTrue(self.stepLed(4)[1])
        self.env.takeMidiOutput()
        c.press("step16").wait(100)
        self.assertEqual(self.ccMessages(), [(74, 33)])

    # ---- length, random start, probability phase, lane lock, routed LEDs,
    # CC step locks ----

    def paramId(self, name):
        for i in range(GenSequence.paramCount()):
            if GenSequence.paramName(i) == name:
                return i
        self.fail("no parameter " + name)

    def stepTrace(self, ms):
        """plays ms, returns the steps played (each change once)"""
        engine = self.env.sequencer.engine
        steps = []
        for _ in range(ms // 5):
            self.controller.wait(5)
            step = engine.genCurrentStep(0)
            if not steps or steps[-1] != step:
                steps.append(step)
        return steps

    def test_ui_length(self):
        seq = self.genTrack().genTrack.sequences[0]
        seq.setParam(P_PULSES, 16)
        c = self.controller
        c.selectPage("sequence").wait(100)
        self.shiftF(2)  # CYCLE, row Length (4th)
        for _ in range(3):
            c.right()
        c.encoder().right().right().right().encoder().wait()
        self.assertEqual(seq.length, 3)  # 1/4 bar = 4 steps of 1/16
        c.press("play")
        steps = self.stepTrace(2000)
        c.press("play")
        self.assertEqual(max(steps), 3, "steps 1-4 only")
        self.assertGreaterEqual(steps.count(0), 3, "restarts")
        seq.length = 99
        self.assertEqual(seq.length, 68, "clamped: 64 bars")

    def test_ui_jump(self):
        # Shift + F4: the next step is a random one (3 tries: it may be the
        # next step anyway)
        seq = self.genTrack().genTrack.sequences[0]
        seq.setParam(P_PULSES, 16)
        c = self.controller
        c.selectPage("sequence").wait(100)
        c.press("play")
        c.wait(300)
        jumped = False
        for _ in range(3):
            before = self.stepTrace(20)[-1]
            c.down("shift").wait(5).press("f4").up("shift")
            steps = [before] + self.stepTrace(400)
            if any(b != (a + 1) % 16 for a, b in zip(steps, steps[1:]) if a != b):
                jumped = True
                break
        c.press("play")
        self.assertTrue(jumped, "a step out of order after JUMP")

    def test_ui_new_prob_phase(self):
        seq = self.genTrack().genTrack.sequences[0]
        phase = self.paramId("Phase")
        seq.setParam(phase, 7)
        c = self.controller
        c.selectPage("sequence").wait(100)
        c.down("shift").wait(10).press("f5").up("shift").wait(50)
        self.assertNotEqual(seq.param(phase), 7)
        # in a cycle slot: the slot's own value
        before = seq.param(phase)
        self.shiftF(2)
        c.press("step2").wait()  # edit slot 2
        c.down("shift").wait(10).press("f5").up("shift").wait(50)
        self.assertEqual(seq.param(phase), before, "pattern value kept")
        self.assertNotEqual(seq.cycleParam(1, phase), before)

    def test_ui_lane_lock(self):
        gen = self.genTrack().genTrack
        c = self.controller
        c.selectPage("sequence").wait(100)
        self.shiftF(3)  # RANDOM
        c.press("step1").wait()  # lane Steps, row Lock (7th)
        for _ in range(6):
            c.right()
        c.encoder().right().encoder().wait()
        self.assertTrue(gen.randomLocked(0))
        self.assertFalse(gen.randomLocked(1))
        steps, pulses = gen.randomValues(0), gen.randomValues(1)
        c.press("step16").wait()  # new values: not for the locked lane
        self.assertEqual(gen.randomValues(0), steps)
        self.assertNotEqual(gen.randomValues(1), pulses)
        c.encoder().left().encoder().wait()
        self.assertFalse(gen.randomLocked(0))

    def test_routed_pulse_leds(self):
        # routed Pulses: the step LEDs show the routed pulses
        seq = self.genTrack().genTrack.sequences[0]
        seq.setParam(P_PULSES, 2)
        p = self.env.sequencer.model.project
        route = p.routing.routes[0]
        route.target = sequencer.Routing.Target.GenPulses
        route.tracks = 1
        route.source = sequencer.Routing.Source.CvIn1
        route.min = 0.125  # 8 of 0..64
        route.max = 0.125
        c = self.controller
        c.selectPage("sequence").wait(200)
        greens = sum(self.stepLed(i)[1] for i in range(16))
        route.target = getattr(sequencer.Routing.Target, "None")
        c.wait(50)
        self.assertEqual(greens, 8)

    def test_cc_step_locks(self):
        # Shift + F1: STEPS; 4 steps; step key 3 selects step 3, Knob 1 +16
        # locks CC70 to 80 there (the knob is 64): played 80 on step 3, 64
        # on step 4; Shift + step key 3 clears the step
        gen = self.ccTrack()
        seq = gen.sequences[0]
        c = self.controller
        c.selectPage("sequence").wait(100)
        self.shiftF(1)
        c.encoder()
        for _ in range(12):
            c.left()
        c.encoder().wait()
        self.assertEqual(seq.param(P_STEPS), 4)
        c.press("step3").wait()
        for _ in range(3):
            c.right()  # Knob 1
        c.encoder()
        for _ in range(16):
            c.right()
        c.encoder().wait(50)
        self.assertEqual(seq.ccLock(2, 0), 80)
        self.assertEqual(gen.knobValue(0), 64, "the knob's own value is kept")
        self.assertTrue(self.stepLed(2)[0], "red: the step edited")
        self.env.takeMidiOutput()
        c.press("play")
        c.wait(2000)
        c.press("play")
        c.wait(50)
        values = [v for n, v in self.ccMessages() if n == 70]
        self.assertGreaterEqual(values.count(80), 3)
        self.assertGreaterEqual(values.count(64), 3)
        self.assertTrue(all(a != b for a, b in zip(values, values[1:])), "80 and 64 alternate")
        c.down("shift").wait(10).press("step3").up("shift").wait(50)
        self.assertEqual(seq.ccLock(2, 0), -1)

    def test_cc_lock_kinds(self):
        # a pattern with note locks takes no CC locks (and the other way)
        gen = self.ccTrack()
        seq = gen.sequences[0]
        self.assertEqual(seq.setLockParam(1, P_VELOCITY, 50), 0)
        self.assertEqual(seq.setCcLock(2, 0, 80), 3)
        c = self.controller
        c.selectPage("sequence").wait(100)
        c.down("shift").wait(10).press("f1").up("shift").wait(10)
        c.down("shift").wait(10).press("step2").up("shift").wait(50)  # clears step 2
        self.assertEqual(seq.setCcLock(2, 0, 80), 0)
        self.assertEqual(seq.setLockParam(1, P_VELOCITY, 50), 3)

    # ---- keyboard, harmony, free divisions, hand pulses ----

    def test_pitch_keyboard(self):
        # PITCH: step keys 1-12 = C4..B4 (keys 15/16: octave), in the edit
        # target
        seq = self.genTrack().genTrack.sequences[0]
        before = seq.pitches()
        c = self.controller
        c.selectPage("sequence").wait(100)
        c.press("f2").wait()
        note = 61 if 61 not in before else 62
        c.press("step%d" % (note - 60 + 1)).wait()
        self.assertIn(note, seq.pitches())
        self.assertTrue(self.stepLed(note - 60)[1], "green: in the menu")
        c.press("step%d" % (note - 60 + 1)).wait()
        self.assertEqual(seq.pitches(), before)
        c.press("step16").press("step1").wait()  # octave up: C5
        self.assertIn(72, seq.pitches())
        c.press("step1").press("step15").wait()  # back
        self.assertEqual(seq.pitches(), before)
        # cycle slot 2: only the slot's menu
        self.shiftF(2)
        c.press("step2").wait()
        c.press("f2").wait()
        c.press("step%d" % (note - 60 + 1)).wait()
        self.assertEqual(seq.pitches(), before, "pattern menu kept")
        self.assertEqual(seq.cycleParam(1, P_NUM_PITCHES), len(before) + 1)

    def test_pitch_keyboard_limits(self):
        seq = self.genTrack().genTrack.sequences[0]
        seq.setParam(P_NUM_PITCHES, 1)
        only = seq.pitches()[0]
        c = self.controller
        c.selectPage("sequence").wait(100)
        c.press("f2").wait()
        octave = only // 12
        for _ in range(abs(octave - 5)):
            c.press("step16" if octave > 5 else "step15")
        c.press("step%d" % (only % 12 + 1)).wait()
        self.assertEqual(seq.pitches(), [only], "the last note stays")

    def test_pitch_keyboard_user_scale(self):
        # PITCH row Keys Edit (15th) = User Scale: keys 2-12 toggle the
        # semitones above the root and select Scale = User; the root stays
        seq = self.genTrack().genTrack.sequences[0]
        seq.setParam(P_PULSES, 16)
        seq.setParam(P_NUM_PITCHES, 1)
        seq.setParam(P_PITCH0, 62)  # D4, root C
        scale = self.paramId("Scale")
        c = self.controller
        c.selectPage("sequence").wait(100)
        c.press("f2").wait()
        for _ in range(14):
            c.right()
        c.encoder().right().encoder().wait()
        self.assertEqual(seq.userScale, 0x0fff)
        c.press("step3").wait()  # D out of the scale
        self.assertEqual(seq.userScale, 0x0fff & ~(1 << 2))
        self.assertEqual(seq.printParam(scale), "User")
        self.assertEqual(self.stepLed(2), (False, False))
        self.assertEqual(self.stepLed(0), (True, True), "root: yellow")
        c.press("step1").wait()
        self.assertEqual(seq.userScale, 0x0fff & ~(1 << 2), "the root stays")
        self.assertEqual(seq.pitches(), [62], "the note menu is not edited")
        seq.setParam(P_SUSTAIN, 100)  # the gate is still on when read
        c.press("play")
        c.wait(300)
        note = self.env.sequencer.engine.genVoiceNote(0, 0)
        c.press("play")
        self.assertNotEqual(note, 62, "D is quantized to the scale")
        self.assertIn(note, (61, 63))

    def test_harmony(self):
        # PITCH row Harmony (13th): one note moves one scale step per turn
        seq = self.genTrack().genTrack.sequences[0]
        seq.setParam(P_NUM_PITCHES, 3)
        for i, n in enumerate([60, 64, 67]):
            seq.setParam(P_PITCH0 + i, n)
        before = seq.pitches()
        c = self.controller
        c.selectPage("sequence").wait(100)
        c.press("f2").wait()
        for _ in range(12):
            c.right()
        c.encoder().right().encoder().wait()
        after = seq.pitches()
        self.assertEqual(len(after), 3)
        moved = [n for n in after if n not in before]
        self.assertEqual(len(moved), 1, "one note moved")
        self.assertGreater(sum(after), sum(before), "upwards")

    def test_free_division(self):
        # RHYTHM row Free Div. (7th): ticks at 96 PPQN, Shift: 1/16 steps;
        # 48 ticks = 1/8: half the steps of 1/16
        seq = self.genTrack().genTrack.sequences[0]
        seq.setParam(P_PULSES, 16)
        seq.setParam(P_DIVISION, 12)  # Free
        seq.freeDiv = 24
        c = self.controller
        c.selectPage("sequence").wait(100)
        for _ in range(6):
            c.right()
        c.encoder().down("shift").right().up("shift").encoder().wait()
        self.assertEqual(seq.freeDiv, 48)
        c.encoder().right().left().encoder().wait()
        self.assertEqual(seq.freeDiv, 48)
        c.press("play")
        steps = self.stepTrace(2000)
        c.press("play")
        self.assertTrue(6 <= len(steps) <= 10, "about 8 steps of 1/8 in 2 s: %s" % steps)

    def test_free_time(self):
        # REPEAT row Free Time (6th)
        seq = self.genTrack().genTrack.sequences[0]
        seq.repFreeDiv = 24
        c = self.controller
        c.selectPage("sequence").wait(100)
        c.press("f4").wait()
        for _ in range(5):
            c.right()
        c.encoder().right().right().right().encoder().wait()
        self.assertEqual(seq.repFreeDiv, 27)

    def test_hand_pulses_clear(self):
        # STEPS row Hand Pulses (3rd): turning clears added/removed pulses
        seq = self.genTrack().genTrack.sequences[0]
        seq.setParam(P_PULSES, 4)
        euclid = [seq.isPulse(i) for i in range(16)]
        seq.toggleStep(1)
        seq.toggleStep(0)
        self.assertEqual((seq.pulsesAdded, seq.pulsesRemoved), (1, 1))
        c = self.controller
        c.selectPage("sequence").wait(100)
        self.shiftF(1)
        c.right().right()
        c.encoder().left().encoder().wait()
        self.assertEqual((seq.pulsesAdded, seq.pulsesRemoved), (0, 0))
        self.assertEqual([seq.isPulse(i) for i in range(16)], euclid)

    def fxTrack(self, hold=False):
        gen = self.genTrack().genTrack
        gen.kind = sequencer.GenTrack.Kind.FX
        gen.fxHold = hold
        gen.voices = 3
        gen.setMidiOutput(True, 0)
        gen.sequences[0].setParam(P_PULSES, 4)
        return gen

    def midiIn(self, note, on):
        msg = core.MidiMessage.makeNoteOn(0, note, 100) if on else core.MidiMessage.makeNoteOff(0, note)
        self.env.simulator.sendMidi(0, msg)
        self.controller.wait(10)

    def test_fx_plays_held_notes(self):
        self.fxTrack()
        self.midiIn(64, True)
        self.midiIn(60, True)
        self.assertEqual(sorted(self.env.sequencer.engine.genFxNotes(0)), [60, 64])
        notes = self.noteOns(1900)
        self.assertEqual(sorted(set(n for n, _ in notes)), [60, 64])
        self.assertEqual(len(notes), 8, "4 pulses x 2 notes")

    def test_fx_silent_without_notes(self):
        self.fxTrack()
        self.assertEqual(self.noteOns(1900), [])

    def test_fx_release_and_hold(self):
        self.fxTrack(hold=False)
        self.midiIn(62, True)
        self.midiIn(62, False)
        self.controller.wait(50)
        self.assertEqual(self.env.sequencer.engine.genFxNotes(0), [], "released without hold")
        self.env.sequencer.model.project.tracks[0].genTrack.fxHold = True
        self.midiIn(62, True)
        self.midiIn(62, False)
        self.controller.wait(50)
        self.assertEqual(self.env.sequencer.engine.genFxNotes(0), [62], "held")

    def test_fx_thru(self):
        # Pulses 0: a key plays at once, 3 repeats at 1/32 follow (62.5 ms
        # at 120 BPM), its note off comes with the release; stopped: nothing
        gen = self.fxTrack()
        seq = gen.sequences[0]
        seq.setParam(P_PULSES, 0)
        seq.setParam(self.paramId("Rpts."), 3)
        c = self.controller
        c.press("play")
        c.wait(300)
        self.env.takeMidiOutput()
        self.midiIn(67, True)
        ons, t = [], 10
        first = [m for m in self.env.takeMidiOutput() if (m[1] & 0xf0) == 0x90 and m[3] > 0]
        self.assertEqual([(m[2], m[3]) for m in first], [(67, 100)], "the key plays at once")
        for _ in range(60):
            c.wait(10)
            t += 10
            for m in self.env.takeMidiOutput():
                if (m[1] & 0xf0) == 0x90 and m[3] > 0:
                    ons.append((t, m[2], m[3]))
        self.assertEqual([(n, v) for _, n, v in ons], [(67, 100)] * 3, "3 repeats of the key")
        for i, (when, _, _) in enumerate(ons):
            self.assertAlmostEqual(when, 62.5 * (i + 1), delta=15)
        self.midiIn(67, False)
        offs = [m for m in self.env.takeMidiOutput() if m[2] == 67 and ((m[1] & 0xf0) == 0x80 or m[3] == 0)]
        self.assertEqual(len(offs), 1, "the key's note off at the release")
        c.press("play")
        c.wait(50)
        self.env.takeMidiOutput()
        self.midiIn(67, True)
        self.midiIn(67, False)
        c.wait(100)
        self.assertEqual(self.env.takeMidiOutput(), [], "stopped: nothing")

    def test_fx_key_count_reset(self):
        # a key released while the type is not FX is not seen: the held
        # chord must still be replaceable afterwards
        gen = self.fxTrack(hold=True)
        engine = self.env.sequencer.engine
        self.midiIn(60, True)
        gen.kind = sequencer.GenTrack.Kind.Note
        self.controller.wait(20)
        self.midiIn(60, False)
        gen.kind = sequencer.GenTrack.Kind.FX
        self.controller.wait(20)
        self.midiIn(64, True)
        self.midiIn(64, False)
        self.assertEqual(engine.genFxNotes(0), [64], "type change: new chord")
        # the same for a change of the MIDI input
        self.midiIn(67, True)
        gen.fxSource.channel = 1
        self.controller.wait(20)
        self.midiIn(67, False)  # channel 1: not seen
        gen.fxSource.channel = 0
        self.controller.wait(20)
        self.midiIn(69, True)
        self.midiIn(69, False)
        self.assertEqual(engine.genFxNotes(0), [69], "MIDI input change: new chord")

    def test_pattern_paste_cycles_locks(self):
        gen = self.genTrack().genTrack
        src, dst = gen.sequences[0], gen.sequences[1]
        src.setParam(P_PULSES, 4)
        src.numCycles = 2
        self.assertEqual(src.setCycleParam(1, P_VELOCITY, 40), 0)
        self.assertEqual(src.setLockParam(2, P_VELOCITY, 30), 0)
        src.setRetrig(3, True)
        dst.numCycles = 3
        self.assertEqual(dst.setLockParam(5, P_VELOCITY, 20), 0)
        clip = self.env.sequencer.model.clipBoard
        clip.copyPattern(0)
        self.assertTrue(clip.canPastePattern())
        clip.pastePattern(1)
        self.assertEqual(dst.param(P_PULSES), 4)
        self.assertEqual(dst.numCycles, 2)
        self.assertEqual(dst.cycleParam(1, P_VELOCITY), 40)
        self.assertEqual(dst.lockParam(2, P_VELOCITY), 30)
        self.assertTrue(dst.retrig(3))
        self.assertEqual(dst.lockCount(5), 0, "old locks of the target gone")

    def test_track_page_type_and_save(self):
        track = self.genTrack()
        gen = track.genTrack
        c = self.controller
        c.selectPage("track").wait(100)
        c.encoder().right().encoder().wait()  # Type: CC
        self.assertEqual(gen.kind, sequencer.GenTrack.Kind.CC)
        gen.setKnobCc(3, 12)
        gen.setKnobAmount(3, -50)
        gen.fxHold = True
        data = track.writeBytes()
        gen.clear()
        self.assertTrue(track.readBytes(data))
        gen = track.genTrack
        self.assertEqual(gen.kind, sequencer.GenTrack.Kind.CC)
        self.assertEqual(gen.knobCc(3), 12)
        self.assertEqual(gen.knobAmount(3), -50)
        self.assertTrue(gen.fxHold)

