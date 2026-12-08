#include "GenSequence.h"
#include "ProjectVersion.h"

#include <algorithm>

static const char *divisionName(int division) {
    static const char *names[GEN_DIV_COUNT] = {
        "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64",
        "1/3", "1/6", "1/12", "1/24", "1/48", "Free"
    };
    return (division >= 0 && division < GEN_DIV_COUNT) ? names[division] : "?";
}

static const char *noteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

static void printNote(StringBuilder &str, int note) {
    str("%s%d", noteNames[note % 12], note / 12 - 1);
}

void GenSequence::clear() {
    gen_track_init(&_gen);
    gen_cycles_init(&_cycles);
    gen_locks_init(&_locks);
}

// sets a parameter; pulses and rotate stay within the steps
static void setClamped(gen_track_t &gen, int id, int value) {
    gen_param_set(&gen, id, value);
    if (gen.pulses > gen.steps) {
        gen.pulses = gen.steps;
    }
    if (gen.rotate >= gen.steps) {
        gen.rotate = gen.steps - 1;
    }
}

static int editStep(int id, bool shift) {
    if (!shift) {
        return 1;
    }
    // octaves for notes, larger steps for wide ranges
    int min, max;
    gen_param_range(id, &min, &max);
    if (id == GEN_P_TRANSPOSE || id >= GEN_P_PITCH0) {
        return 12;
    }
    return (max - min > 40) ? 10 : 1;
}

void GenSequence::setParam(int id, int value) {
    gen_track_t before = _gen;
    setClamped(_gen, id, value);
    gen_cycles_follow(&_cycles, &before, &_gen);
    gen_locks_follow(&_locks, &before, &_gen);
}

void GenSequence::editParam(int id, int value, bool shift) {
    editParamIn(id, value, shift, EditTarget());
}

gen_track_t GenSequence::genIn(EditTarget target) const {
    gen_track_t out = _gen;
    if (target.cycle >= 0) {
        gen_cycle_apply(&_gen, &_cycles, target.cycle, &out);
    } else if (target.step >= 0) {
        gen_lock_apply(&_gen, &_locks, target.step, &out);
    }
    return out;
}

int GenSequence::paramIn(int id, EditTarget target) const {
    gen_track_t gen = genIn(target);
    return gen_param_get(&gen, id);
}

bool GenSequence::hasValueIn(int id, EditTarget target) const {
    int value;
    if (target.cycle >= 0) {
        return gen_cycle_get(&_cycles, target.cycle, id, &value);
    } else if (target.step >= 0) {
        return gen_lock_get(&_locks, target.step, id, &value);
    }
    return false;
}

GenSequence::EditResult GenSequence::setParamIn(int id, int value, EditTarget target) {
    if (target.own()) {
        setParam(id, value);
        return EditResult::Ok;
    }
    if (target.cycle < 0 && !gen_lockable(id)) {
        return EditResult::NotLockable;
    }
    gen_track_t before = genIn(target);
    gen_track_t after = before;
    setClamped(after, id, value);
    int result = target.cycle >= 0 ?
        gen_cycle_store(&_cycles, target.cycle, &_gen, &before, &after) :
        gen_lock_store(&_locks, target.step, &_gen, &before, &after);
    if (result == -2) {
        return EditResult::NotLockable;
    }
    if (result == -3) {
        return EditResult::OtherLocks;
    }
    return result < 0 ? EditResult::PoolFull : EditResult::Ok;
}

GenSequence::EditResult GenSequence::editParamIn(int id, int value, bool shift, EditTarget target) {
    int min, max;
    gen_param_range(id, &min, &max);
    int newValue = clamp(paramIn(id, target) + value * editStep(id, shift), min, max);
    return setParamIn(id, newValue, target);
}

void GenSequence::printParamIn(int id, EditTarget target, StringBuilder &str) const {
    gen_track_t gen = genIn(target);
    printValueOf(gen, id, gen_param_get(&gen, id), str);
}

void GenSequence::printParam(int id, StringBuilder &str) const {
    printValue(id, param(id), str);
}

void GenSequence::printValue(int id, int value, StringBuilder &str) const {
    printValueOf(_gen, id, value, str);
}

void GenSequence::printValueOf(const gen_track_t &gen, int id, int value, StringBuilder &str) {
    switch (id) {
    case GEN_P_DIVISION:
    case GEN_P_REP_DIVISION:
        str(divisionName(value));
        break;
    case GEN_P_SCALE:
        str(gen_scale_name(value));
        break;
    case GEN_P_ROOT:
        str(noteNames[value % 12]);
        break;
    case GEN_P_STYLE:
        str(gen_style_name(value));
        break;
    case GEN_P_PHRASE:
        str(gen_phrase_name(value));
        break;
    case GEN_P_GROOVE:
        str(gen_groove_name(value));
        break;
    case GEN_P_REPEATS:
        if (value >= GEN_REPEATS_INF) {
            str("Inf");
        } else {
            str("%d", value);
        }
        break;
    case GEN_P_TIMING_MULT:
        str("x%d", 1 << value);
        break;
    case GEN_P_SUSTAIN:
    case GEN_P_PROB_PHASE:
        str("%d", value);
        break;
    case GEN_P_ACCENT:
    case GEN_P_PROBABILITY:
        str("%+d%%", value);
        break;
    case GEN_P_TRANSPOSE:
    case GEN_P_VOICING:
    case GEN_P_RANGE:
    case GEN_P_TIMING:
    case GEN_P_DELAY:
    case GEN_P_RAMP:
    case GEN_P_PACE:
        str("%+d", value);
        break;
    default:
        if (id >= GEN_P_PITCH0 && id < GEN_P_COUNT) {
            if (id - GEN_P_PITCH0 >= gen.num_pitches) {
                str("-");
            } else {
                printNote(str, value);
            }
        } else {
            str("%d", value);
        }
        break;
    }
}

// The generator parameters are stored as libgen's versioned block
// (gen_track_pack()) with a length byte, so newer libgen versions can grow it.
// Cycles and locks are libgen structs of bytes with their own version byte,
// stored as they are with a length byte (Version34).
void GenSequence::write(VersionedSerializedWriter &writer) const {
    uint8_t buf[GEN_PACKED_SIZE];
    uint8_t size = uint8_t(gen_track_pack(&_gen, buf, sizeof(buf)));
    writer.write(size);
    writer.write(buf, size);

    static_assert(sizeof(gen_cycles_t) < 256 && sizeof(gen_locks_t) < 256, "length byte");
    writer.write(uint8_t(sizeof(_cycles)));
    writer.write(&_cycles, sizeof(_cycles));
    writer.write(uint8_t(sizeof(_locks)));
    writer.write(&_locks, sizeof(_locks));
}

// reads a block with a length byte into 'data' if length and version match
static bool readBlock(VersionedSerializedReader &reader, void *data, size_t len, uint8_t version) {
    uint8_t size = 0;
    reader.read(size);
    uint8_t buf[255];
    reader.read(buf, size, 0);
    if (size != len || buf[0] != version) {
        return false;
    }
    std::memcpy(data, buf, len);
    return true;
}

void GenSequence::read(VersionedSerializedReader &reader) {
    uint8_t size = 0;
    reader.read(size);
    uint8_t buf[255];
    reader.read(buf, size, 0);
    if (gen_track_unpack(&_gen, buf, size) != 0) {
        gen_track_init(&_gen);
    }

    gen_cycles_init(&_cycles);
    gen_locks_init(&_locks);
    if (reader.dataVersion() >= ProjectVersion::Version34) {
        if (readBlock(reader, &_cycles, sizeof(_cycles), GEN_CYCLES_VERSION)) {
            gen_cycles_sanitize(&_cycles);
        } else {
            gen_cycles_init(&_cycles);
        }
        if (readBlock(reader, &_locks, sizeof(_locks), GEN_LOCKS_VERSION)) {
            gen_locks_sanitize(&_locks);
        } else {
            gen_locks_init(&_locks);
        }
    }
}
