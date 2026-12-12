import testframework as tf
from testsim import sequencer

Screensaver = sequencer.Settings.Screensaver


class ScreensaverTest(tf.UiTest):

    def setUp(self):
        super().setUp()
        self.settings = self.env.sequencer.model.settings
        self.settings.screensaver = Screensaver.Min1

    def screen(self):
        """returns (lit pixel count, max brightness)"""
        self.controller.wait(100)
        pixels = self.env.lcd()
        return sum(1 for p in pixels if p), max(pixels)

    def assertAwake(self):
        lit, brightest = self.screen()
        self.assertGreater(lit, 200, "screen should show the page")
        self.assertEqual(brightest, 15)

    def assertAsleep(self):
        lit, brightest = self.screen()
        self.assertGreater(lit, 0, "screensaver should show the tempo")
        self.assertLess(lit, 100, "screensaver should be mostly dark")
        self.assertLessEqual(brightest, 3, "screensaver should be dim")

    def test_settings(self):
        self.settings.clear()
        self.assertEqual(self.settings.screensaver, Screensaver.Min10)
        self.assertEqual(self.settings.screensaverMinutes, 10)
        self.settings.screensaver = Screensaver.Off
        self.assertEqual(self.settings.screensaverMinutes, 0)

    def test_starts_after_timeout(self):
        c = self.controller
        c.wait(50000)
        self.assertAwake()
        c.wait(15000)
        self.assertAsleep()

    def test_moves(self):
        c = self.controller
        c.wait(65000)
        first = self.env.lcd()
        c.wait(1000)
        self.assertAsleep()
        self.assertNotEqual(first, self.env.lcd(), "screensaver should move")

    def test_wake_key_is_dropped(self):
        c = self.controller
        project = self.env.sequencer.model.project
        self.assertEqual(project.selectedTrackIndex, 0)
        c.wait(65000)
        self.assertAsleep()
        c.press("track3")
        self.assertAwake()
        self.assertEqual(project.selectedTrackIndex, 0, "waking key should do nothing")
        c.press("track3")
        self.assertEqual(project.selectedTrackIndex, 2, "keys work again once awake")

    def test_wake_encoder_is_dropped(self):
        c = self.controller
        project = self.env.sequencer.model.project
        # project page: select tempo and start editing it
        c.right().encoder()
        c.wait(65000)
        self.assertAsleep()
        c.right()
        self.assertAwake()
        self.assertEqual(project.tempo, 120, "waking turn should do nothing")
        c.right()
        self.assertEqual(project.tempo, 121, "turns work again once awake")

    def test_wake_encoder_press_is_dropped(self):
        c = self.controller
        project = self.env.sequencer.model.project
        c.right()
        c.wait(65000)
        self.assertAsleep()
        c.encoder()  # down and up are both dropped, no edit mode
        self.assertAwake()
        c.right()
        self.assertEqual(project.tempo, 120, "waking press should not start editing")

    def test_input_resets_timer(self):
        c = self.controller
        c.wait(40000)
        c.press("track2")
        c.wait(40000)
        self.assertAwake()
        c.wait(25000)
        self.assertAsleep()

    def test_held_key_keeps_awake(self):
        c = self.controller
        c.down("shift")
        c.wait(70000)
        self.assertAwake()
        c.up("shift")

    def test_off(self):
        self.settings.screensaver = Screensaver.Off
        self.controller.wait(70000)
        self.assertAwake()
