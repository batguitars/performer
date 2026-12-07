import testframework as tf
from testsim import sequencer

TrackMode = sequencer.Track.TrackMode
GenSequence = sequencer.GenSequence

# libgen parameter IDs (gen_param_t)
P_STEPS = 0
P_PULSES = 1
P_DIVISION = 3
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

    def test_track_page_edit(self):
        seq = self.genTrack().genTrack.sequences[0]
        c = self.controller
        c.selectPage("track").wait(100)
        # first row: steps, edit +1
        c.encoder().right().encoder().wait()
        self.assertEqual(seq.param(P_STEPS), 17)
        # next row: pulses +2
        c.right().encoder().right().right().encoder().wait()
        self.assertEqual(seq.param(P_PULSES), 2)
