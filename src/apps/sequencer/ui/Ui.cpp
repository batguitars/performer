#include "Config.h"

#include "Ui.h"
#include "Key.h"

#include "core/Debug.h"
#include "core/profiler/Profiler.h"
#include "core/utils/StringBuilder.h"

#include "model/Model.h"

Ui::Ui(Model &model, Engine &engine, Lcd &lcd, ButtonLedMatrix &blm, Encoder &encoder) :
    _model(model),
    _engine(engine),
    _lcd(lcd),
    _blm(blm),
    _encoder(encoder),
    _frameBuffer(CONFIG_LCD_WIDTH, CONFIG_LCD_HEIGHT, _frameBufferData),
    _canvas(_frameBuffer),
    _pageManager(_pages),
    _pageContext({ _messageManager, _pageKeyState, _globalKeyState, _model, _engine }),
    _pages(_pageManager, _pageContext),
    _controllerManager(model, engine)
{
}

void Ui::init() {
    _pageKeyState.reset();
    _globalKeyState.reset();

    _pageManager.setPageSwitchHandler([this] (Page *page) {
        _pageKeyState.reset();
    });

    _pageManager.push(&_pages.top);
    _pages.top.init();
#ifdef CONFIG_ENABLE_INTRO
    _pageManager.push(&_pages.intro);
#endif
    _pageManager.push(&_pages.startup);

    _engine.setMidiReceiveHandler([this] (MidiPort port, uint8_t cable, const MidiMessage &message) {
        if (!_receiveMidiEvents.writable()) {
            DBG("ui midi buffer overflow");
            _receiveMidiEvents.read();
        }
        _receiveMidiEvents.write({ port, cable, message });
        return port == MidiPort::UsbMidi && _controllerManager.isConnected();
    });

    _engine.setUsbMidiConnectHandler([this] (uint16_t vendorId, uint16_t productId) {
        _messageManager.showMessage("USB MIDI DEVICE CONNECTED");
        _controllerManager.connect(vendorId, productId);
    });

    _engine.setUsbMidiDisconnectHandler([this] () {
        _messageManager.showMessage("USB MIDI DEVICE DISCONNECTED");
        _controllerManager.disconnect();
    });

    _engine.setMessageHandler([this] (const char *text, uint32_t duration) {
        _messageManager.showMessage(text, duration);
    });

    _lastFrameBufferUpdateTicks = os::ticks();
    _lastControllerUpdateTicks = os::ticks();
    _lastInputTicks = os::ticks();
}

void Ui::update() {
    handleKeys();
    handleEncoder();
    handleMidi();

    // abort if track engines are not consistent with model
    if (!_engine.trackEnginesConsistent()) {
        return;
    }

    _leds.clear();
    _pageManager.updateLeds(_leds);
    _blm.setLeds(_leds.array());

    // update display at target fps
    uint32_t currentTicks = os::ticks();
    updateScreensaver(currentTicks);
    uint32_t intervalTicks = os::time::ms(1000 / _pageManager.fps());
    if (currentTicks - _lastFrameBufferUpdateTicks >= intervalTicks) {
        // pages are always drawn, some of them advance their state in draw()
        _pageManager.draw(_canvas);
        _messageManager.update();
        _messageManager.draw(_canvas);
        if (_screensaverActive) {
            drawScreensaver(_canvas, currentTicks);
        }
        _lcd.draw(_frameBuffer.data());
        _lastFrameBufferUpdateTicks += intervalTicks;
    }

    intervalTicks = os::time::ms(1000 / _controllerManager.fps());
    if (currentTicks - _lastControllerUpdateTicks >= intervalTicks) {
        if (!_engine.isSuspended()) {
            _controllerManager.update();
        }
        _lastControllerUpdateTicks += intervalTicks;
    }
}

void Ui::showAssert(const char *filename, int line, const char *msg) {
    _canvas.setColor(0);
    _canvas.fill();

    _canvas.setColor(0xf);
    _canvas.setFont(Font::Small);
    _canvas.drawText(4, 10, "FATAL ERROR");

    _canvas.setFont(Font::Tiny);
    _canvas.drawTextMultiline(4, 20, CONFIG_LCD_WIDTH - 8, msg);

    if (filename) {
        FixedStringBuilder<128> str("%s:%d", filename, line);
        _canvas.drawTextMultiline(4, 40, CONFIG_LCD_WIDTH - 8, str);
    }

    _canvas.drawText(4, 58, "PRESS ENCODER TO RESET");

    _lcd.draw(_frameBuffer.data());
}

void Ui::handleKeys() {
    ButtonLedMatrix::Event event;
    while (_blm.nextEvent(event)) {
        bool isDown = event.action() == ButtonLedMatrix::Event::KeyDown;
        if (screensaverInput(isDown ? ScreensaverInput::KeyDown : ScreensaverInput::KeyUp)) {
            continue;
        }
        _pageKeyState[event.value()] = isDown;
        _globalKeyState[event.value()] = isDown;
        Key key(event.value(), _globalKeyState);
        KeyEvent keyEvent(isDown ? Event::KeyDown : Event::KeyUp, key);
        _pageManager.dispatchEvent(keyEvent);
        if (isDown) {
            KeyPressEvent keyPressEvent = _keyPressEventTracker.process(key);
            _pageManager.dispatchEvent(keyPressEvent);
        }
    }
}

void Ui::handleEncoder() {
    Encoder::Event event;
    while (_encoder.nextEvent(event)) {
        switch (event) {
        case Encoder::Left:
        case Encoder::Right: {
            if (screensaverInput(ScreensaverInput::Turn)) {
                break;
            }
            EncoderEvent encoderEvent(event == Encoder::Left ? -1 : 1, _pageKeyState[Key::Encoder]);
            _pageManager.dispatchEvent(encoderEvent);
            break;
        }
        case Encoder::Down:
        case Encoder::Up: {
            bool isDown = event == Encoder::Down;
            if (screensaverInput(isDown ? ScreensaverInput::KeyDown : ScreensaverInput::KeyUp)) {
                break;
            }
            _pageKeyState[Key::Encoder] = isDown ? 1 : 0;
            _globalKeyState[Key::Encoder] = isDown ? 1 : 0;
            Key key(Key::Encoder, _globalKeyState);
            KeyEvent keyEvent(isDown ? Event::KeyDown : Event::KeyUp, key);
            _pageManager.dispatchEvent(keyEvent);
            if (isDown) {
                KeyPressEvent keyPressEvent = _keyPressEventTracker.process(key);
                _pageManager.dispatchEvent(keyPressEvent);
            }
            break;
        }
        }
    }
}

void Ui::handleMidi() {
    while (_receiveMidiEvents.readable()) {
        auto receiveEvent = _receiveMidiEvents.read();
        if (!_controllerManager.recvMidi(receiveEvent.port, receiveEvent.cable, receiveEvent.message)) {
            // only process events from cable 0
            if (receiveEvent.cable == 0) {
                MidiEvent midiEvent(receiveEvent.port, receiveEvent.message);
                _pageManager.dispatchEvent(midiEvent);
            }
        }
    }
}

bool Ui::screensaverInput(ScreensaverInput input) {
    _lastInputTicks = os::ticks();

    if (_screensaverActive) {
        // wake up, the waking input does nothing else
        _screensaverActive = false;
        _screensaverHeldKeys = input == ScreensaverInput::KeyDown ? 1 : 0;
        return true;
    }

    // drop all input until the keys pressed to wake up are released, so pages never get
    // a key up without its key down (no key reaches the pages while the screensaver is on)
    if (_screensaverHeldKeys > 0) {
        switch (input) {
        case ScreensaverInput::KeyDown: ++_screensaverHeldKeys; break;
        case ScreensaverInput::KeyUp:   --_screensaverHeldKeys; break;
        case ScreensaverInput::Turn:    break;
        }
        return true;
    }

    return false;
}

void Ui::updateScreensaver(uint32_t currentTicks) {
    if (_screensaverActive) {
        return;
    }

    int minutes = _model.settings().screensaverMinutes();
    if (minutes == 0 || _globalKeyState.any() || _screensaverHeldKeys > 0) {
        _lastInputTicks = currentTicks;
        return;
    }

    if (currentTicks - _lastInputTicks >= os::time::ms(uint32_t(minutes) * 60 * 1000)) {
        _screensaverActive = true;
    }
}

// bounces t back and forth between 0 and range
static int pingPong(uint32_t t, int range) {
    if (range <= 0) {
        return 0;
    }
    int i = t % uint32_t(2 * range);
    return i < range ? i : 2 * range - i;
}

void Ui::drawScreensaver(Canvas &canvas, uint32_t currentTicks) {
    canvas.setBlendMode(BlendMode::Set);
    canvas.setColor(0);
    canvas.fill();

    // a dim tempo readout that drifts slowly, so no pixel stays lit
    FixedStringBuilder<16> str("%.1f%s", _engine.tempo(), _engine.clockRunning() ? " >" : "");

    canvas.setFont(Font::Tiny);
    canvas.setColor(0x3);

    int w = canvas.textWidth(str);
    int h = 5;
    uint32_t steps = currentTicks / os::time::ms(200);
    int x = pingPong(steps, CONFIG_LCD_WIDTH - w);
    int y = h + pingPong(steps * 3 / 5, CONFIG_LCD_HEIGHT - h);
    canvas.drawText(x, y, str);
}
