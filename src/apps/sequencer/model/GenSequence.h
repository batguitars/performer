#pragma once

#include "Config.h"
#include "Serialize.h"

#include "core/math/Math.h"
#include "core/utils/StringBuilder.h"

#include "libgen/gen.h"

#include <cstdint>
#include <cstring>

// One pattern of a Gen track: the parameters of the libgen generator
// (gen_track_t), its cycles (variations played one per loop) and its step
// locks / retrigger steps. Edited by parameter ID (gen_param_t).
//
// Edits go to the pattern's own values, to a cycle slot or to the locks of
// a step ("edit target"). Edits of the own values move the cycle and lock
// values by the same amount (relative edit).
class GenSequence {
public:
    // where an edit goes: cycle slot 0-15 or step 0-63, -1 = none (both -1:
    // the pattern's own values)
    struct EditTarget {
        int8_t cycle = -1;
        int8_t step = -1;
        bool own() const { return cycle < 0 && step < 0; }
    };

    enum class EditResult {
        Ok,
        PoolFull,       // no room for more cycle values / locks
        NotLockable,    // the parameter can't be locked to a step
        OtherLocks,     // the steps have locks of the other kind (CC / note)
    };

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

    // everything but the track index (clipboard)
    void setData(const GenSequence &other) {
        _gen = other._gen;
        _cycles = other._cycles;
        _locks = other._locks;
    }

    // parameters by ID

    static int paramCount() { return GEN_P_COUNT; }
    static const char *paramName(int id) { return gen_param_name(id); }

    int param(int id) const { return gen_param_get(&_gen, id); }
    // clamped to the range; pulses and rotate stay within the steps. The
    // pitch menu is kept as edited (the engine plays a sanitized copy).
    // Cycle and lock values of the parameter move along.
    void setParam(int id, int value);

    void editParam(int id, int value, bool shift);
    void printParam(int id, StringBuilder &str) const;
    // a value of the parameter (e.g. a routed one)
    void printValue(int id, int value, StringBuilder &str) const;
    static void printValueOf(const gen_track_t &gen, int id, int value, StringBuilder &str);

    // parameters as edited in a target (cycle slot or step locks applied)
    gen_track_t genIn(EditTarget target) const;
    int paramIn(int id, EditTarget target) const;
    // 1 if the target has its own value for the parameter
    bool hasValueIn(int id, EditTarget target) const;
    EditResult setParamIn(int id, int value, EditTarget target);
    EditResult editParamIn(int id, int value, bool shift, EditTarget target);
    void printParamIn(int id, EditTarget target, StringBuilder &str) const;

    // cycles

    // length: the pattern restarts after it (also in the middle of its
    // steps, each restart is a loop: the next cycle plays); 0 = off, see
    // gen_length_ticks(). The same in all cycles and steps.
    int length() const { return _gen.length; }
    void setLength(int length) { _gen.length = clamp(length, int(GEN_LENGTH_OFF), int(GEN_LENGTH_MAX)); }

    const gen_cycles_t &cycles() const { return _cycles; }
    int numCycles() const { return _cycles.num_cycles; }
    void setNumCycles(int count) { _cycles.num_cycles = clamp(count, 1, GEN_MAX_CYCLES); }
    bool cycleMuted(int slot) const { return gen_cycle_muted(&_cycles, slot); }
    void setCycleMuted(int slot, bool muted) { gen_cycle_mute(&_cycles, slot, muted); }
    int cycleEdits(int slot) const { return gen_cycle_edits(&_cycles, slot); }
    void clearCycle(int slot) { gen_cycle_clear(&_cycles, slot); }
    bool copyCycle(int from, int to) { return gen_cycle_copy(&_cycles, from, to) >= 0; }

    // step locks and retrigger steps

    const gen_locks_t &locks() const { return _locks; }
    int lockCount(int step) const { return gen_lock_count(&_locks, step); }
    void clearLocks(int step) { gen_lock_clear(&_locks, step); }
    bool retrig(int step) const { return gen_retrig(&_locks, step); }
    void setRetrig(int step, bool on) { gen_retrig_set(&_locks, step, on); }

    static bool lockable(int id) { return gen_lockable(id); }

    // CC tracks: knob values locked to steps (the steps and division of the
    // pattern clock them); value < 0 removes the lock
    bool ccLock(int step, int knob, int &value) const { return gen_cc_lock_get(&_locks, step, knob, &value); }
    EditResult setCcLock(int step, int knob, int value) {
        if (value < 0) {
            gen_cc_lock_unset(&_locks, step, knob);
            return EditResult::Ok;
        }
        int result = gen_cc_lock_set(&_locks, step, knob, std::min(value, 127));
        return result == -3 ? EditResult::OtherLocks : (result < 0 ? EditResult::PoolFull : EditResult::Ok);
    }

    // trackIndex

    int trackIndex() const { return _trackIndex; }

    //----------------------------------------
    // Methods
    //----------------------------------------

    GenSequence() { clear(); }

    void clear();

    void write(VersionedSerializedWriter &writer) const;
    void read(VersionedSerializedReader &reader);

    // cycles and locks are only bytes (no padding)
    bool operator==(const GenSequence &other) const {
        return gen_track_equal(&_gen, &other._gen) &&
            std::memcmp(&_cycles, &other._cycles, sizeof(_cycles)) == 0 &&
            std::memcmp(&_locks, &other._locks, sizeof(_locks)) == 0;
    }
    bool operator!=(const GenSequence &other) const { return !(*this == other); }

private:
    void setTrackIndex(int trackIndex) { _trackIndex = trackIndex; }

    int8_t _trackIndex = -1;
    gen_track_t _gen;
    gen_cycles_t _cycles;
    gen_locks_t _locks;

    friend class GenTrack;
};
