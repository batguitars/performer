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
}

void GenSequence::setParam(int id, int value) {
    gen_param_set(&_gen, id, value);
    if (_gen.pulses > _gen.steps) {
        _gen.pulses = _gen.steps;
    }
    if (_gen.rotate >= _gen.steps) {
        _gen.rotate = _gen.steps - 1;
    }
}

void GenSequence::editParam(int id, int value, bool shift) {
    int min, max;
    gen_param_range(id, &min, &max);
    int step = 1;
    if (shift) {
        // octaves for notes, larger steps for wide ranges
        if (id == GEN_P_TRANSPOSE || id >= GEN_P_PITCH0) {
            step = 12;
        } else if (max - min > 40) {
            step = 10;
        }
    }
    setParam(id, std::max(min, std::min(max, param(id) + value * step)));
}

void GenSequence::printParam(int id, StringBuilder &str) const {
    printValue(id, param(id), str);
}

void GenSequence::printValue(int id, int value, StringBuilder &str) const {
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
            if (id - GEN_P_PITCH0 >= _gen.num_pitches) {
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
void GenSequence::write(VersionedSerializedWriter &writer) const {
    uint8_t buf[GEN_PACKED_SIZE];
    uint8_t size = uint8_t(gen_track_pack(&_gen, buf, sizeof(buf)));
    writer.write(size);
    writer.write(buf, size);
}

void GenSequence::read(VersionedSerializedReader &reader) {
    uint8_t size = 0;
    reader.read(size);
    uint8_t buf[255];
    reader.read(buf, size, 0);
    if (gen_track_unpack(&_gen, buf, size) != 0) {
        gen_track_init(&_gen);
    }
}
