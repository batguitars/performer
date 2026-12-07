#include "GenTrackEngine.h"

#include "Engine.h"
#include "Groove.h"

#include "core/Debug.h"

static constexpr uint32_t TicksPerGenTick = CONFIG_PPQN / GEN_PPQN;
static_assert(CONFIG_PPQN % GEN_PPQN == 0, "PPQN must be a multiple of GEN_PPQN");

static constexpr int MaxEvents = 32;

// shared by all Gen tracks (the engine ticks them one after another)
static gen_event_t events[MaxEvents];
static gen_track_t playTrack;

void GenTrackEngine::reset() {
    gen_state_reset(&_state);
    _started = false;
    _startTick = 0;
    _noteCount = 0;
    _activity = false;
    _gateOutput = false;
    _cvOutput = 0.f;
    _gateQueue.clear();
    _cvQueue.clear();

    changePattern();
}

void GenTrackEngine::restart() {
    gen_state_reset(&_state);
    _started = false;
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
        // the model keeps edits as entered (e.g. an unsorted pitch menu)
        playTrack = _sequence->gen();
        gen_track_sanitize(&playTrack);
        int count = gen_tick(&playTrack, &_state, genTick, events, MaxEvents);

        // mono: one note per offset, the lowest of a chord; queued in time
        // order (pushReplace() drops the entries after the new one)
        int order[MaxEvents];
        int num = 0;
        for (int i = 0; i < count; ++i) {
            const auto &e = events[i];
            bool skip = false;
            for (int j = 0; j < count && !skip; ++j) {
                skip = j != i && events[j].offset == e.offset &&
                    (events[j].note < e.note || (events[j].note == e.note && j < i));
            }
            if (skip) {
                continue;
            }
            int k = num++;
            while (k > 0 && events[order[k - 1]].offset > e.offset) {
                order[k] = order[k - 1];
                --k;
            }
            order[k] = i;
        }

        for (int k = 0; k < num; ++k) {
            const auto &e = events[order[k]];
            uint32_t on = Groove::applySwing(tick + e.offset * TicksPerGenTick, swing());
            uint32_t off = on + e.length * TicksPerGenTick;
            _gateQueue.pushReplace({ on, true });
            _gateQueue.pushReplace({ off, false });
            _cvQueue.push({ on, (int(e.note) - 60) * (1.f / 12.f) });
            ++_noteCount;
        }
    }

    auto &midiOutputEngine = _engine.midiOutputEngine();

    TickResult result = TickResult::NoUpdate;

    while (!_gateQueue.empty() && tick >= _gateQueue.front().tick) {
        result |= TickResult::GateUpdate;
        _activity = _gateQueue.front().gate;
        _gateOutput = !mute() && _activity;
        midiOutputEngine.sendGate(_track.trackIndex(), _gateOutput);
        _gateQueue.pop();
    }

    while (!_cvQueue.empty() && tick >= _cvQueue.front().tick) {
        if (!mute()) {
            result |= TickResult::CvUpdate;
            _cvOutput = _cvQueue.front().cv;
            midiOutputEngine.sendCv(_track.trackIndex(), _cvOutput);
            midiOutputEngine.sendSlide(_track.trackIndex(), false);
        }
        _cvQueue.pop();
    }

    return result;
}

void GenTrackEngine::update(float dt) {
}

void GenTrackEngine::changePattern() {
    _sequence = &_genTrack.sequence(pattern());
}

float GenTrackEngine::sequenceProgress() const {
    int steps = _sequence->gen().steps;
    return (_state.pos < 0 || steps <= 1) ? 0.f : float(_state.pos) / (steps - 1);
}
