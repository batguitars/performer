#pragma once

#include "TrackEngine.h"
#include "SortedQueue.h"

#include "libgen/gen.h"

// Plays a Gen track: libgen generates the notes at GEN_PPQN (every
// CONFIG_PPQN / GEN_PPQN engine ticks). Mono for now: one gate and one CV,
// the lowest note of a chord sets the CV; the MIDI output follows gate/CV.
class GenTrackEngine : public TrackEngine {
public:
    GenTrackEngine(Engine &engine, const Model &model, Track &track, const TrackEngine *linkedTrackEngine) :
        TrackEngine(engine, model, track, linkedTrackEngine),
        _genTrack(track.genTrack())
    {
        reset();
    }

    virtual Track::TrackMode trackMode() const override { return Track::TrackMode::Gen; }

    virtual void reset() override;
    virtual void restart() override;
    virtual TickResult tick(uint32_t tick) override;
    virtual void update(float dt) override;

    virtual void changePattern() override;

    virtual bool activity() const override { return _activity; }
    virtual bool gateOutput(int index) const override { return _gateOutput; }
    virtual float cvOutput(int index) const override { return _cvOutput; }
    virtual float sequenceProgress() const override;

    const GenSequence &sequence() const { return *_sequence; }
    // step played last (-1: none yet)
    int currentStep() const { return _state.pos; }
    // notes generated since the reset (for tests)
    uint32_t noteCount() const { return _noteCount; }

private:
    GenTrack &_genTrack;
    GenSequence *_sequence;

    gen_state_t _state;
    bool _started;
    uint32_t _startTick;
    uint32_t _noteCount;

    bool _activity;
    bool _gateOutput;
    float _cvOutput;

    struct Gate {
        uint32_t tick;
        bool gate;
    };

    struct GateCompare {
        bool operator()(const Gate &a, const Gate &b) {
            return a.tick < b.tick;
        }
    };

    SortedQueue<Gate, 16, GateCompare> _gateQueue;

    struct Cv {
        uint32_t tick;
        float cv;
    };

    struct CvCompare {
        bool operator()(const Cv &a, const Cv &b) {
            return a.tick < b.tick;
        }
    };

    SortedQueue<Cv, 16, CvCompare> _cvQueue;
};
