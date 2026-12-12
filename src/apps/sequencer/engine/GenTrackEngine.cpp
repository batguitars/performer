#include "GenTrackEngine.h"

#include "Engine.h"
#include "Groove.h"

#include "MidiUtils.h"

#include "core/Debug.h"
#include "core/midi/MidiMessage.h"

static constexpr uint32_t TicksPerGenTick = CONFIG_PPQN / GEN_PPQN;
static_assert(CONFIG_PPQN % GEN_PPQN == 0, "PPQN must be a multiple of GEN_PPQN");

static constexpr int MaxEvents = 32;
static_assert(MaxEvents >= GEN_TICK_MAX_EVENTS, "a generator tick must fit");

// shared by all Gen tracks (the engine ticks them one after another)
static gen_event_t events[MaxEvents];
static gen_track_t playTrack;
static gen_work_t work;
static gen_track_t fxTrack;
static gen_cc_event_t ccEvents[GEN_CC_KNOBS];

static float noteToCv(int note) {
    return (note - 60) * (1.f / 12.f);
}

static float velocityToCv(int velocity) {
    return velocity * (5.f / 127.f);
}

void GenTrackEngine::reset() {
    releaseAll();
    thruReset();
    for (auto &voice : _voices) {
        voice.note = 60; // 0 V until the first note
        voice.velocity = 0;
    }
    gen_state_reset(&_state);
    _started = false;
    _startTick = 0;
    _noteCount = 0;
    _nextId = 0;
    _activity = false;
    _queue.clear();
    _kind = _genTrack.kind();
    gen_cc_state_reset(&_ccState);
    _ccTick = 0;

    changePattern();
    updateCcOutputs();
}

void GenTrackEngine::restart() {
    gen_state_reset(&_state);
    _started = false;
}

void GenTrackEngine::sendMidiNote(const Voice &voice, bool on) {
    if (!_genTrack.midiOutputEnabled()) {
        return;
    }
    const auto &target = _genTrack.midiOutput();
    int channel = (target.channel() + voice.channel) & 0x0f; // random channel lane
    auto message = on ? MidiMessage::makeNoteOn(channel, voice.note, voice.velocity) : MidiMessage::makeNoteOff(channel, voice.note);
    _engine.sendMidi(MidiPort(target.port()), 0, message);
}

void GenTrackEngine::sendCc(int cc, int value) {
    if (!_genTrack.midiOutputEnabled() || mute()) {
        return;
    }
    const auto &target = _genTrack.midiOutput();
    _engine.sendMidi(MidiPort(target.port()), 0, MidiMessage::makeControlChange(target.channel(), cc, value));
}

// the type changed: notes off, the new type starts from the beginning;
// FX keys forgotten when the type or the MIDI input changed
void GenTrackEngine::syncKind() {
    if (_genTrack.kind() != _kind) {
        releaseAll();
        _queue.clear();
        _activity = false;
        _kind = _genTrack.kind();
        gen_state_reset(&_state);
        gen_cc_state_reset(&_ccState);
        thruReset();
        // FX: the keys released meanwhile were not seen (a stale key count
        // would keep a held chord from being replaced)
        gen_fx_reset(&_fx);
    }
    // the same for a change of the MIDI input
    if (_genTrack.fxSource() != _fxSource) {
        _fxSource = _genTrack.fxSource();
        gen_fx_reset(&_fx);
        // the keys' notes end now (their releases come from the old input)
        for (int i = 0; i < _thruHeld; ++i) {
            const auto &k = _thru[i];
            if (k.voice >= 0 && _voices[k.voice].gate && _voices[k.voice].id == k.id) {
                noteOff(k.voice);
            }
        }
        thruReset();
    }
}

// the steps and division of the pattern clock the CC step locks
void GenTrackEngine::updateCcOutputs() {
    const gen_track_t *gen = _sequence ? &_sequence->gen() : nullptr;
    const gen_locks_t *locks = _sequence ? &_sequence->locks() : nullptr;
    for (int k = 0; k < GEN_CC_KNOBS; ++k) {
        _ccOut[k] = gen_cc_output_at(&_genTrack.cc(), gen, locks, k, _ccTick);
    }
}

void GenTrackEngine::noteOff(int voiceIndex) {
    auto &voice = _voices[voiceIndex];
    if (voice.midi) {
        sendMidiNote(voice, false);
        voice.midi = false;
    }
    voice.gate = false;
    voice.hasOff = false;
}

void GenTrackEngine::releaseAll() {
    for (int i = 0; i < MaxVoices; ++i) {
        noteOff(i);
        _voices[i].onTick = 0;
    }
}

int GenTrackEngine::noteOn(uint32_t tick, const Event &event) {
    int voices = _genTrack.voices();

    // a free voice (released longest ago), else the oldest one that did not
    // start on this tick
    int voiceIndex = -1;
    for (int i = 0; i < voices; ++i) {
        const auto &v = _voices[i];
        if (!v.gate && (voiceIndex < 0 || v.onTick < _voices[voiceIndex].onTick)) {
            voiceIndex = i;
        }
    }
    if (voiceIndex < 0) {
        for (int i = 0; i < voices; ++i) {
            const auto &v = _voices[i];
            if (v.onTick != tick && (voiceIndex < 0 || v.onTick < _voices[voiceIndex].onTick)) {
                voiceIndex = i;
            }
        }
    }
    if (voiceIndex < 0) {
        return -1; // more notes at once than voices: the lowest ones play
    }

    noteOff(voiceIndex);

    auto &voice = _voices[voiceIndex];
    voice.onTick = tick;
    voice.id = _nextId++;
    voice.note = event.note;
    voice.velocity = event.velocity;
    voice.channel = event.channel;
    voice.gate = true;
    if (!mute()) {
        sendMidiNote(voice, true);
        voice.midi = true;
    }
    ++_noteCount;

    voice.hasOff = event.length > 0;
    voice.offTick = tick + event.length;
    return voiceIndex;
}

// FX pass-through: a key plays at once (held until released) and starts
// its repeats in libgen; they come with the next generator ticks
void GenTrackEngine::thruKey(int note, int velocity, bool on) {
    if (on) {
        if (_thruHeld >= ThruHeld) {
            return;
        }
        uint8_t outVelocity = 0, outChannel = 0;
        int out = gen_fx_thru_key(&playTrack, &_sequence->cycles(), &_genTrack.random(), &_sequence->locks(),
                                  &_state, _genTick, uint8_t(note), uint8_t(velocity), _thruHeld == 0,
                                  &outVelocity, &outChannel, &work);
        auto &k = _thru[_thruHeld++];
        k.key = uint8_t(note);
        k.voice = -1;
        k.id = 0;
        if (out >= 0) {
            Event event = { _engine.tick(), 0, uint8_t(out), outVelocity, outChannel };
            int voice = noteOn(_engine.tick(), event);
            if (voice >= 0) {
                k.voice = int8_t(voice);
                k.id = _voices[voice].id;
            }
        }
    } else {
        int i = 0;
        while (i < _thruHeld && _thru[i].key != note) {
            ++i;
        }
        if (i >= _thruHeld) {
            return; // pressed before the start, or not passed through
        }
        auto k = _thru[i];
        for (; i < _thruHeld - 1; ++i) {
            _thru[i] = _thru[i + 1];
        }
        --_thruHeld;
        // the voice may have been taken by another note meanwhile
        if (k.voice >= 0 && _voices[k.voice].gate && _voices[k.voice].id == k.id) {
            noteOff(k.voice);
        }
    }
}

void GenTrackEngine::tickNotes(uint32_t tick, uint32_t genTick) {
    // the model keeps edits as entered (e.g. an unsorted pitch menu);
    // routed parameters replace the pattern's values
    playTrack = _sequence->gen();
    _genTrack.applyRouting(playTrack);
    gen_track_sanitize(&playTrack);

    // FX: the held notes are the note menu; none: play nothing (the
    // generator keeps running)
    // FX with Pulses 0 passes the keys through: their repeats come from
    // gen_tick_work()
    bool silent = false;
    if (_kind == GenTrack::Kind::FX) {
        playTrack.kind = GEN_KIND_FX; // the type belongs to the track here
        if (gen_fx_menu(&playTrack, _fx.notes, _fx.count, &fxTrack) > 0) {
            playTrack = fxTrack;
        } else {
            silent = !gen_fx_thru(&playTrack);
        }
    }
    _genTick = genTick;
    // cycles and locks of the pattern, random lanes of the track
    // (evolution changes the lane values)
    int count = gen_tick_work(&playTrack, &_sequence->cycles(), &_genTrack.random(), &_sequence->locks(),
                              &_state, genTick, events, MaxEvents, &work);
    if (silent) {
        count = 0;
    }

    // queue the notes ordered by time, then pitch (lowest first)
    int order[MaxEvents];
    for (int i = 0; i < count; ++i) {
        int k = i;
        while (k > 0 && (events[order[k - 1]].offset > events[i].offset ||
                         (events[order[k - 1]].offset == events[i].offset && events[order[k - 1]].note > events[i].note))) {
            order[k] = order[k - 1];
            --k;
        }
        order[k] = i;
    }
    for (int k = 0; k < count; ++k) {
        const auto &e = events[order[k]];
        // the queue holds QueueSize - 1 events (a full one would look empty)
        if (_queue.size() >= QueueSize - 1) {
            break;
        }
        uint32_t on = Groove::applySwing(tick + e.offset * TicksPerGenTick, swing());
        uint32_t length = std::max<uint32_t>(1, uint32_t(e.length) * TicksPerGenTick);
        Event event = { on, uint16_t(std::min<uint32_t>(length, 0xffff)), e.note, e.velocity, e.channel };
        _queue.push(event);
    }
}

void GenTrackEngine::tickCc(uint32_t genTick) {
    _ccTick = genTick;
    int count = gen_cc_tick_at(&_genTrack.cc(), &_ccState, &_sequence->gen(), &_sequence->locks(),
                               genTick, ccEvents, GEN_CC_KNOBS);
    for (int i = 0; i < count; ++i) {
        sendCc(ccEvents[i].cc, ccEvents[i].value);
    }
    if (genTick % GEN_CC_RES == 0) {
        updateCcOutputs();
    }
}

TrackEngine::TickResult GenTrackEngine::tick(uint32_t tick) {
    ASSERT(_sequence != nullptr, "invalid sequence");

    // the generator starts on a bar (tick 0 after start, or the next bar when
    // the track was switched to Gen while running)
    if (!_started && tick % _engine.measureDivisor() == 0) {
        _started = true;
        _startTick = tick;
    }

    syncKind();

    uint32_t jumpSeed = _jumpSeed;
    if (jumpSeed) {
        _jumpSeed = 0;
        gen_jump(&_sequence->gen(), &_state, jumpSeed);
    }

    if (_started && (tick - _startTick) % TicksPerGenTick == 0) {
        uint32_t genTick = (tick - _startTick) / TicksPerGenTick;
        if (_kind == GenTrack::Kind::CC) {
            tickCc(genTick);
        } else {
            tickNotes(tick, genTick);
        }
    }

    TickResult result = TickResult::NoUpdate;
    // note offs first: a voice ending now can play a note starting now
    for (int i = 0; i < MaxVoices; ++i) {
        auto &voice = _voices[i];
        if (voice.gate && voice.hasOff && int32_t(tick - voice.offTick) >= 0) {
            noteOff(i);
            result |= TickResult::GateUpdate;
        }
    }
    while (!_queue.empty() && tick >= _queue.front().tick) {
        Event event = _queue.front();
        _queue.pop();
        noteOn(tick, event);
        result |= TickResult::GateUpdate | TickResult::CvUpdate;
    }

    _activity = false;
    for (int i = 0; i < _genTrack.voices(); ++i) {
        _activity |= _voices[i].gate;
    }

    return result;
}

bool GenTrackEngine::receiveMidi(MidiPort port, const MidiMessage &message) {
    // a type or MIDI input change resets the keys: first, so a key pressed
    // right after the change is kept
    syncKind();
    if (_genTrack.kind() != GenTrack::Kind::FX || !(message.isNoteOn() || message.isNoteOff())) {
        return false;
    }
    if (!MidiUtils::matchSource(port, message, _genTrack.fxSource())) {
        return false;
    }
    bool on = message.isNoteOn() && message.velocity() > 0;
    gen_fx_note(&_fx, message.note(), on, _genTrack.fxHold());

    // pass-through (Pulses 0): only while running (the repeats need the
    // clock); releases always, so no note hangs
    if (_engine.state().running() && _started && _sequence) {
        playTrack = _sequence->gen();
        _genTrack.applyRouting(playTrack);
        gen_track_sanitize(&playTrack);
        playTrack.kind = GEN_KIND_FX;
        if (!on || gen_fx_thru(&playTrack)) {
            thruKey(message.note(), message.velocity(), on);
        }
    }
    return true;
}

void GenTrackEngine::update(float dt) {
    syncKind();

    // CC: knobs edited in the UI and the preset request are sent from here
    // (engine task), also when stopped
    if (_genTrack.kind() == GenTrack::Kind::CC) {
        const auto &cc = _genTrack.cc();
        bool presets = _sendPresets;
        _sendPresets = 0;
        for (int k = 0; k < GEN_CC_KNOBS; ++k) {
            bool touched = _touchKnob[k];
            _touchKnob[k] = 0;
            if (touched || (presets && (cc.knob[k].flags & GEN_CC_PRESET))) {
                sendCc(cc.knob[k].cc, gen_cc_touch_at(&cc, &_ccState, _sequence ? &_sequence->gen() : nullptr,
                                                      _sequence ? &_sequence->locks() : nullptr, k, _ccTick));
            }
        }
        updateCcOutputs();
    }

    // FX: without hold the chord ends with the last key
    if (!_genTrack.fxHold() && _fx.down == 0 && _fx.count > 0) {
        gen_fx_reset(&_fx);
    }

    // stopped: release the notes (no more note offs come)
    if (!_engine.state().running()) {
        bool active = false;
        for (const auto &voice : _voices) {
            active |= voice.gate || voice.midi;
        }
        if (active) {
            releaseAll();
            _activity = false;
            _queue.clear();
        }
        thruReset();
    }
}

void GenTrackEngine::changePattern() {
    _sequence = &_genTrack.sequence(pattern());
}

bool GenTrackEngine::gateOutput(int index) const {
    if (_kind == GenTrack::Kind::CC) {
        return false;
    }
    const auto &voice = _voices[index % _genTrack.voices()];
    return !mute() && voice.gate;
}

float GenTrackEngine::cvOutput(int index) const {
    if (_kind == GenTrack::Kind::CC) {
        return _ccOut[index % GEN_CC_KNOBS] * (5.f / 127.f);
    }
    int voices = _genTrack.voices();
    index %= voices * _genTrack.voiceSignalCount();
    const auto &voice = _voices[index % voices];
    return index < voices ? noteToCv(voice.note) : velocityToCv(voice.velocity);
}

int GenTrackEngine::randomPos(int target) const {
    uint32_t genTick = _started ? (_engine.tick() - _startTick) / TicksPerGenTick : 0;
    return gen_random_pos(&_genTrack.random(), target, &_state, genTick);
}

int GenTrackEngine::voiceNote(int voice) const {
    return (voice >= 0 && voice < MaxVoices && _voices[voice].gate) ? _voices[voice].note : -1;
}

float GenTrackEngine::sequenceProgress() const {
    int steps = _sequence->gen().steps;
    return (_state.pos < 0 || steps <= 1) ? 0.f : float(_state.pos) / (steps - 1);
}
