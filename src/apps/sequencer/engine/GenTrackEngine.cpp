#include "GenTrackEngine.h"

#include "Engine.h"
#include "Groove.h"

#include "core/Debug.h"
#include "core/midi/MidiMessage.h"

static constexpr uint32_t TicksPerGenTick = CONFIG_PPQN / GEN_PPQN;
static_assert(CONFIG_PPQN % GEN_PPQN == 0, "PPQN must be a multiple of GEN_PPQN");

static constexpr int MaxEvents = 32;

// shared by all Gen tracks (the engine ticks them one after another)
static gen_event_t events[MaxEvents];
static gen_track_t playTrack;
static gen_work_t work;

static float noteToCv(int note) {
    return (note - 60) * (1.f / 12.f);
}

static float velocityToCv(int velocity) {
    return velocity * (5.f / 127.f);
}

void GenTrackEngine::reset() {
    releaseAll();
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

    changePattern();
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
    int channel = target.channel();
    auto message = on ? MidiMessage::makeNoteOn(channel, voice.note, voice.velocity) : MidiMessage::makeNoteOff(channel, voice.note);
    _engine.sendMidi(MidiPort(target.port()), 0, message);
}

void GenTrackEngine::noteOff(int voiceIndex) {
    auto &voice = _voices[voiceIndex];
    if (voice.midi) {
        sendMidiNote(voice, false);
        voice.midi = false;
    }
    voice.gate = false;
}

void GenTrackEngine::releaseAll() {
    for (int i = 0; i < MaxVoices; ++i) {
        noteOff(i);
        _voices[i].onTick = 0;
    }
}

void GenTrackEngine::noteOn(uint32_t tick, const Event &event) {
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
        return; // more notes at once than voices: the lowest ones play
    }

    noteOff(voiceIndex);

    auto &voice = _voices[voiceIndex];
    voice.onTick = tick;
    voice.id = _nextId++;
    voice.note = event.note;
    voice.velocity = event.velocity;
    voice.gate = true;
    if (!mute()) {
        sendMidiNote(voice, true);
        voice.midi = true;
    }
    ++_noteCount;

    if (_queue.size() < QueueSize - 1) {
        Event off = { tick + event.length, 0, voice.id, event.note, 0, int8_t(voiceIndex), false };
        _queue.push(off);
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

    if (_started && (tick - _startTick) % TicksPerGenTick == 0) {
        uint32_t genTick = (tick - _startTick) / TicksPerGenTick;

        // the model keeps edits as entered (e.g. an unsorted pitch menu);
        // routed parameters replace the pattern's values
        playTrack = _sequence->gen();
        _genTrack.applyRouting(playTrack);
        gen_track_sanitize(&playTrack);
        // cycles and locks of the pattern, random lanes of the track
        // (evolution changes the lane values)
        int count = gen_tick_work(&playTrack, &_sequence->cycles(), &_genTrack.random(), &_sequence->locks(),
                                  &_state, genTick, events, MaxEvents, &work);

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
            if (_queue.size() >= QueueSize - 2) {
                break; // keep room for the note offs
            }
            uint32_t on = Groove::applySwing(tick + e.offset * TicksPerGenTick, swing());
            uint32_t length = std::max<uint32_t>(1, uint32_t(e.length) * TicksPerGenTick);
            Event event = { on, uint16_t(std::min<uint32_t>(length, 0xffff)), 0, e.note, e.velocity, -1, true };
            _queue.push(event);
        }
    }

    TickResult result = TickResult::NoUpdate;
    while (!_queue.empty() && tick >= _queue.front().tick) {
        Event event = _queue.front();
        _queue.pop();
        if (event.on) {
            noteOn(tick, event);
        } else if (event.voice >= 0 && _voices[event.voice].gate && _voices[event.voice].id == event.id) {
            noteOff(event.voice);
        }
        result |= TickResult::GateUpdate | TickResult::CvUpdate;
    }

    _activity = false;
    for (int i = 0; i < _genTrack.voices(); ++i) {
        _activity |= _voices[i].gate;
    }

    return result;
}

void GenTrackEngine::update(float dt) {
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
    }
}

void GenTrackEngine::changePattern() {
    _sequence = &_genTrack.sequence(pattern());
}

bool GenTrackEngine::gateOutput(int index) const {
    const auto &voice = _voices[index % _genTrack.voices()];
    return !mute() && voice.gate;
}

float GenTrackEngine::cvOutput(int index) const {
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
