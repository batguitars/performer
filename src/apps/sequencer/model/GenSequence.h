#pragma once

#include "Config.h"
#include "Serialize.h"

#include "core/utils/StringBuilder.h"

#include "libgen/gen.h"

#include <cstdint>

// One pattern of a Gen track: the parameters of the libgen generator
// (gen_track_t). Edited by parameter ID (gen_param_t).
class GenSequence {
public:
    //----------------------------------------
    // Properties
    //----------------------------------------

    const gen_track_t &gen() const { return _gen; }

    // toggles the pulse on a step (0..steps-1) as played: removes a
    // Euclidean or added pulse, or adds one
    void toggleStep(int step) {
        if (step >= 0 && step < _gen.steps) {
            gen_toggle_step(&_gen, step);
        }
    }
    void setGen(const gen_track_t &gen) {
        _gen = gen;
        gen_track_sanitize(&_gen);
    }

    // parameters by ID

    static int paramCount() { return GEN_P_COUNT; }
    static const char *paramName(int id) { return gen_param_name(id); }

    int param(int id) const { return gen_param_get(&_gen, id); }
    // clamped to the range; pulses and rotate stay within the steps. The
    // pitch menu is kept as edited (the engine plays a sanitized copy).
    void setParam(int id, int value);

    void editParam(int id, int value, bool shift);
    void printParam(int id, StringBuilder &str) const;
    // a value of the parameter (e.g. a routed one)
    void printValue(int id, int value, StringBuilder &str) const;

    // trackIndex

    int trackIndex() const { return _trackIndex; }

    //----------------------------------------
    // Methods
    //----------------------------------------

    GenSequence() { clear(); }

    void clear();

    void write(VersionedSerializedWriter &writer) const;
    void read(VersionedSerializedReader &reader);

    bool operator==(const GenSequence &other) const {
        return gen_track_equal(&_gen, &other._gen);
    }
    bool operator!=(const GenSequence &other) const { return !(*this == other); }

private:
    void setTrackIndex(int trackIndex) { _trackIndex = trackIndex; }

    int8_t _trackIndex = -1;
    gen_track_t _gen;

    friend class GenTrack;
};
