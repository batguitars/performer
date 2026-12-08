#pragma once

#include "Config.h"
#include "Types.h"
#include "GenSequence.h"
#include "MidiConfig.h"
#include "ModelUtils.h"
#include "Routing.h"
#include "Serialize.h"

#include "core/math/Math.h"

#include <array>

// Track mode "Gen": a live algorithmic generator (libgen) per pattern.
//
// Outputs: 'voices' gate outputs and 'voices' x signals CV outputs (pitch,
// optionally velocity), numbered like a MIDI/CV track: CV outputs first
// carry the pitch of all voices, then their velocity. Optionally the notes
// go to a MIDI port/channel as well (polyphonic, with velocity).
class GenTrack {
public:
    //----------------------------------------
    // Types
    //----------------------------------------

    typedef std::array<GenSequence, CONFIG_PATTERN_COUNT + CONFIG_SNAPSHOT_COUNT> GenSequenceArray;

    static constexpr int MaxVoices = 8;
    static constexpr int KnobCount = GEN_CC_KNOBS;

    // what the track plays: notes, CCs (14 knobs, also on the CV outputs),
    // or notes from MIDI in (FX: the held notes replace the note menu)
    enum class Kind : uint8_t {
        Note,
        CC,
        FX,
        Last,
    };

    static const char *kindName(Kind kind) {
        switch (kind) {
        case Kind::Note:    return "Note";
        case Kind::CC:      return "CC";
        case Kind::FX:      return "FX";
        case Kind::Last:    break;
        }
        return nullptr;
    }

    enum class VoiceConfig : uint8_t {
        Pitch,
        PitchVelocity,
        Last,
    };

    static const char *voiceConfigName(VoiceConfig voiceConfig) {
        switch (voiceConfig) {
        case VoiceConfig::Pitch:            return "Pitch";
        case VoiceConfig::PitchVelocity:    return "Pitch+Vel";
        case VoiceConfig::Last:             break;
        }
        return nullptr;
    }

    // routing targets of Gen parameters (track wide, all patterns)
    struct RoutedParam {
        Routing::Target target;
        uint8_t param; // gen_param_t
    };

    static constexpr int RoutedParamCount = 10;
    static const RoutedParam routedParams[RoutedParamCount];

    // routing target of a Gen parameter, Routing::Target::None if it has none
    static Routing::Target routingTarget(int param);

    //----------------------------------------
    // Properties
    //----------------------------------------

    // kind

    Kind kind() const { return _kind; }
    void setKind(Kind kind) { _kind = ModelUtils::clampedEnum(kind); }
    void editKind(int value, bool shift) { setKind(ModelUtils::adjustedEnum(kind(), value)); }
    void printKind(StringBuilder &str) const { str(kindName(kind())); }

    // voices

    int voices() const { return _voices; }
    void setVoices(int voices) {
        _voices = clamp(voices, 1, MaxVoices);
    }

    void editVoices(int value, bool shift) {
        setVoices(voices() + value);
    }

    void printVoices(StringBuilder &str) const {
        str("%d", voices());
    }

    // voiceConfig

    VoiceConfig voiceConfig() const { return _voiceConfig; }
    void setVoiceConfig(VoiceConfig voiceConfig) {
        _voiceConfig = ModelUtils::clampedEnum(voiceConfig);
    }

    void editVoiceConfig(int value, bool shift) {
        setVoiceConfig(ModelUtils::adjustedEnum(voiceConfig(), value));
    }

    void printVoiceConfig(StringBuilder &str) const {
        str(voiceConfigName(voiceConfig()));
    }

    int voiceSignalCount() const { return _voiceConfig == VoiceConfig::PitchVelocity ? 2 : 1; }

    // midiOutput: off, or port + channel

    bool midiOutputEnabled() const { return _midiOutputEnabled; }
    const MidiTargetConfig &midiOutput() const { return _midiOutput; }
    void setMidiOutput(bool enabled, Types::MidiPort port = Types::MidiPort::Midi, int channel = 0) {
        _midiOutputEnabled = enabled;
        _midiOutput.setPort(port);
        _midiOutput.setChannel(channel);
    }

    // 0 = off, then MIDI channels 1-16, USB channels 1-16
    void editMidiOutput(int value, bool shift) {
        int index = _midiOutputEnabled ? 1 + int(_midiOutput.port()) * 16 + _midiOutput.channel() : 0;
        index = clamp(index + value * (shift ? 16 : 1), 0, int(Types::MidiPort::Last) * 16);
        if (index == 0) {
            _midiOutputEnabled = false;
        } else {
            setMidiOutput(true, Types::MidiPort((index - 1) / 16), (index - 1) % 16);
        }
    }

    void printMidiOutput(StringBuilder &str) const {
        if (_midiOutputEnabled) {
            _midiOutput.print(str);
        } else {
            str("Off");
        }
    }

    // FX: MIDI input of the notes, hold (the chord stays after the keys are
    // released, until a new key is pressed with all keys up)

    const MidiSourceConfig &fxSource() const { return _fxSource; }
          MidiSourceConfig &fxSource()       { return _fxSource; }
    bool fxHold() const { return _fxHold; }
    void setFxHold(bool hold) { _fxHold = hold; }
    void editFxHold(int value, bool shift) { setFxHold(value > 0); }
    void printFxHold(StringBuilder &str) const { str(_fxHold ? "On" : "Off"); }

    // CC knobs (track wide: all patterns; playback changes the lane values)

    const gen_cc_t &cc() const { return _cc; }
          gen_cc_t &cc()       { return _cc; }

    int knobValue(int knob) const { return _cc.knob[knob].value; }
    void setKnobValue(int knob, int value) { _cc.knob[knob].value = clamp(value, 0, 127); }
    int knobCc(int knob) const { return _cc.knob[knob].cc; }
    void setKnobCc(int knob, int cc) { _cc.knob[knob].cc = clamp(cc, 0, 127); }
    bool knobPreset(int knob) const { return _cc.knob[knob].flags & GEN_CC_PRESET; }
    void setKnobPreset(int knob, bool preset) {
        _cc.knob[knob].flags = preset ? (_cc.knob[knob].flags | GEN_CC_PRESET) : (_cc.knob[knob].flags & ~GEN_CC_PRESET);
    }
    int knobAmount(int knob) const { return int8_t(_cc.knob[knob].lane.amount); }
    void setKnobAmount(int knob, int amount) { _cc.knob[knob].lane.amount = uint8_t(int8_t(clamp(amount, -100, 100))); }
    int knobPhase(int knob) const { return _cc.knob[knob].lane.phase; }
    void setKnobPhase(int knob, int phase) { _cc.knob[knob].lane.phase = clamp(phase, 0, GEN_LANE_STEPS - 1); }
    int knobSlew(int knob) const { return _cc.knob[knob].lane.slew; }
    void setKnobSlew(int knob, int slew) { _cc.knob[knob].lane.slew = clamp(slew, 0, 100); }
    int ccEvolution() const { return _cc.evolution; }
    void setCcEvolution(int evolution) { _cc.evolution = clamp(evolution, 0, 100); }
    int ccRate() const { return _cc.rate; }
    void setCcRate(int rate) { _cc.rate = clamp(rate, 0, GEN_DIV_FREE - 1); }
    void newCcValues(uint16_t seed) { gen_cc_reseed(&_cc, seed); }

    // random lanes (track wide: all patterns; playback changes the values)

    const gen_random_t &random() const { return _random; }
          gen_random_t &random()       { return _random; }

    int randomAmount(int target) const { return gen_random_amount(&_random, target); }
    void setRandomAmount(int target, int amount) { gen_random_set_amount(&_random, target, amount); }
    int randomPhase(int target) const { return _random.lane[target].phase; }
    void setRandomPhase(int target, int phase) { _random.lane[target].phase = clamp(phase, 0, GEN_LANE_STEPS - 1); }
    int randomSlew(int target) const { return _random.lane[target].slew; }
    void setRandomSlew(int target, int slew) { _random.lane[target].slew = clamp(slew, 0, 100); }
    int randomEvolution() const { return _random.evolution; }
    void setRandomEvolution(int evolution) { _random.evolution = clamp(evolution, 0, 100); }
    int randomRate() const { return _random.rate; }
    // divisions as gen_track_t division, not Free
    void setRandomRate(int rate) { _random.rate = clamp(rate, 0, GEN_DIV_FREE - 1); }
    void newRandomValues(uint16_t seed) { gen_random_reseed(&_random, seed); }
    // locked lane: keeps its values (no evolution, no new values)
    bool randomLocked(int target) const { return gen_random_locked(&_random, target); }
    void setRandomLocked(int target, bool lock) { gen_random_set_lock(&_random, target, lock); }

    // sequences

    const GenSequenceArray &sequences() const { return _sequences; }
          GenSequenceArray &sequences()       { return _sequences; }

    const GenSequence &sequence(int index) const { return _sequences[index]; }
          GenSequence &sequence(int index)       { return _sequences[index]; }

    //----------------------------------------
    // Routing
    //----------------------------------------

    inline bool isRouted(Routing::Target target) const { return Routing::isRouted(target, _trackIndex); }
    inline void printRouted(StringBuilder &str, Routing::Target target) const { Routing::printRouted(str, target, _trackIndex); }
    void writeRouted(Routing::Target target, int intValue, float floatValue);

    // routed value of a Gen parameter (only valid if its target is routed)
    int routedValue(int param) const;

    // the routed parameters replace the pattern's values
    void applyRouting(gen_track_t &gen) const;

    //----------------------------------------
    // Methods
    //----------------------------------------

    GenTrack() { clear(); }

    void clear();

    void gateOutputName(int index, StringBuilder &str) const;
    void cvOutputName(int index, StringBuilder &str) const;

    void write(VersionedSerializedWriter &writer) const;
    void read(VersionedSerializedReader &reader);

private:
    void setTrackIndex(int trackIndex) {
        _trackIndex = trackIndex;
        for (auto &sequence : _sequences) {
            sequence.setTrackIndex(trackIndex);
        }
    }

    int8_t _trackIndex = -1;
    Kind _kind;
    uint8_t _voices;
    VoiceConfig _voiceConfig;
    bool _midiOutputEnabled;
    MidiTargetConfig _midiOutput;
    std::array<int16_t, RoutedParamCount> _routed;
    gen_random_t _random;
    gen_cc_t _cc;
    MidiSourceConfig _fxSource;
    bool _fxHold;

    GenSequenceArray _sequences;

    friend class Track;
};
