#pragma once

#include "TrackEngine.h"
#include "SortedQueue.h"

#include "libgen/gen.h"

// Plays a Gen track: libgen generates the notes at GEN_PPQN (every
// CONFIG_PPQN / GEN_PPQN engine ticks). The notes go to 1-8 voices (gate,
// pitch CV, optionally velocity CV) and optionally to a MIDI port/channel.
// A note gets its voice when it starts: a free voice, else the oldest one
// (not started on the same tick). Notes starting together are handled
// lowest first, so with fewer voices than notes the lowest notes play.
class GenTrackEngine : public TrackEngine {
public:
    GenTrackEngine(Engine &engine, const Model &model, Track &track, const TrackEngine *linkedTrackEngine) :
        TrackEngine(engine, model, track, linkedTrackEngine),
        _genTrack(track.genTrack())
    {
        gen_fx_reset(&_fx);
        _fxSource = _genTrack.fxSource();
        reset();
    }

    virtual Track::TrackMode trackMode() const override { return Track::TrackMode::Gen; }

    virtual void reset() override;
    virtual void restart() override;
    virtual TickResult tick(uint32_t tick) override;
    virtual void update(float dt) override;

    virtual void changePattern() override;

    virtual bool receiveMidi(MidiPort port, const MidiMessage &message) override;

    virtual bool activity() const override { return _activity; }
    virtual bool gateOutput(int index) const override;
    virtual float cvOutput(int index) const override;
    virtual float sequenceProgress() const override;

    const GenSequence &sequence() const { return *_sequence; }
    // step played last (-1: none yet)
    int currentStep() const { return _state.pos; }
    // cycle slot playing now
    int currentCycle() const { return gen_cycle_current(&_sequence->cycles(), &_state); }
    // lane step playing now (0..15) of a random target
    int randomPos(int target) const;
    // FX: notes held from MIDI in (the chord), count
    const gen_fx_t &fxNotes() const { return _fx; }

    // CC: a knob was edited, send its value now (UI task; done in update())
    void touchKnob(int knob) { if (knob >= 0 && knob < GEN_CC_KNOBS) _touchKnob[knob] = 1; }
    // CC: send the preset knobs now
    void sendPresets() { _sendPresets = 1; }
    // CC: value of a knob now (0..127)
    int knobOutput(int knob) const { return _ccOut[knob]; }
    // CC: step of the step locks playing now (-1: not started)
    int ccStep() const { return _started && _sequence ? gen_cc_step(&_sequence->gen(), _ccTick) : -1; }

    // random start: the next step is a random one, the repeats stop (UI
    // task; done in tick())
    void jump(uint16_t seed) { _jumpSeed = seed | 0x10000u; }

    // notes started since the reset (for tests)
    uint32_t noteCount() const { return _noteCount; }
    // MIDI note of a sounding voice, -1 if the voice is off (for tests)
    int voiceNote(int voice) const;

    static constexpr int MaxVoices = GenTrack::MaxVoices;

private:
    struct Voice {
        uint32_t onTick;    // engine tick of the note on (age)
        uint32_t offTick;   // engine tick of the note off (if hasOff)
        uint16_t id;        // note id (FX keys: the voice still plays the key)
        uint8_t note;
        uint8_t velocity;
        uint8_t channel;    // MIDI channel offset (random channel lane)
        bool gate;
        bool midi;          // a MIDI note on was sent
        bool hasOff;        // false: held until noteOff() (FX keys)
    };

    // a note to start; its note off is kept by the voice (offTick), so a
    // voice taken by a later note leaves no stale note off behind
    struct Event {
        uint32_t tick;
        uint16_t length;    // in engine ticks; 0: held (no note off)
        uint8_t note;
        uint8_t velocity;
        uint8_t channel;    // MIDI channel offset
    };

    struct EventCompare {
        bool operator()(const Event &a, const Event &b) {
            return a.tick < b.tick;
        }
    };

    // starts a note (length 0: held, no note off); returns the voice or -1
    int noteOn(uint32_t tick, const Event &event);
    void thruKey(int note, int velocity, bool on);
    void thruReset() { _thruHeld = 0; }
    void noteOff(int voiceIndex);
    void releaseAll();
    void sendMidiNote(const Voice &voice, bool on);
    void sendCc(int cc, int value);
    void tickNotes(uint32_t tick, uint32_t genTick);
    void tickCc(uint32_t genTick);
    void updateCcOutputs();
    void syncKind();

    GenTrack &_genTrack;
    GenSequence *_sequence;

    gen_state_t _state;
    bool _started;
    uint32_t _startTick;
    uint32_t _noteCount;
    uint16_t _nextId;

    bool _activity;
    std::array<Voice, MaxVoices> _voices{};

    GenTrack::Kind _kind = GenTrack::Kind::Note;
    gen_fx_t _fx;
    MidiSourceConfig _fxSource;                 // MIDI input the keys came from
    uint32_t _genTick = 0;                      // generator tick played last

    // FX pass-through: keys held and the voice playing each (its note id;
    // voice -1: nothing played)
    static constexpr int ThruHeld = 8;
    struct ThruKey {
        uint8_t key;
        int8_t voice;
        uint16_t id;
    };
    std::array<ThruKey, ThruHeld> _thru{};
    int _thruHeld = 0;
    gen_cc_state_t _ccState;
    uint32_t _ccTick = 0;                       // generator tick of the CCs
    std::array<uint8_t, GEN_CC_KNOBS> _ccOut{};
    std::array<volatile uint8_t, GEN_CC_KNOBS> _touchKnob{};
    volatile uint8_t _sendPresets = 0;
    volatile uint32_t _jumpSeed = 0;            // 0: no jump requested

    static constexpr int QueueSize = 64;
    SortedQueue<Event, QueueSize, EventCompare> _queue;
};
