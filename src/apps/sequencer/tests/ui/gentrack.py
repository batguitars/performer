from testframework.controller import buttonMap
import testframework as tf
from testsim import sequencer

TrackMode = sequencer.Track.TrackMode
GenSequence = sequencer.GenSequence

# libgen parameter IDs (gen_param_t)
P_STEPS = 0
P_PULSES = 1
P_DIVISION = 3
P_FLAGS = 10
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

