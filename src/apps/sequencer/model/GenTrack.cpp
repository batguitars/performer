#include "GenTrack.h"
#include "ProjectVersion.h"

#include <algorithm>

const GenTrack::RoutedParam GenTrack::routedParams[GenTrack::RoutedParamCount] = {
    { Routing::Target::Transpose,       GEN_P_TRANSPOSE },
    { Routing::Target::Rotate,          GEN_P_ROTATE },
    { Routing::Target::GenPulses,       GEN_P_PULSES },
    { Routing::Target::GenVelocity,     GEN_P_VELOCITY },
    { Routing::Target::GenSustain,      GEN_P_SUSTAIN },
    { Routing::Target::GenVoicing,      GEN_P_VOICING },
    { Routing::Target::GenRepeats,      GEN_P_REPEATS },
    { Routing::Target::GenRange,        GEN_P_RANGE },
    { Routing::Target::GenAccent,       GEN_P_ACCENT },
    { Routing::Target::GenProbability,  GEN_P_PROBABILITY },
};

Routing::Target GenTrack::routingTarget(int param) {
    for (const auto &r : routedParams) {
        if (r.param == param) {
            return r.target;
        }
    }
    return Routing::Target::None;
}

void GenTrack::writeRouted(Routing::Target target, int intValue, float floatValue) {
    for (int i = 0; i < RoutedParamCount; ++i) {
        if (routedParams[i].target == target) {
            _routed[i] = intValue;
        }
    }
}

int GenTrack::routedValue(int param) const {
    for (int i = 0; i < RoutedParamCount; ++i) {
        if (routedParams[i].param == param) {
            return _routed[i];
        }
    }
    return 0;
}

void GenTrack::applyRouting(gen_track_t &gen) const {
    for (int i = 0; i < RoutedParamCount; ++i) {
        const auto &r = routedParams[i];
        if (!isRouted(r.target)) {
            continue;
        }
        int value = _routed[i];
        if (r.param == GEN_P_ROTATE) {
            // the Rotate target is -64..64: wraps around the steps
            int steps = std::max(1, int(gen.steps));
            value = ((value % steps) + steps) % steps;
        }
        gen_param_set(&gen, r.param, value);
    }
}

void GenTrack::clear() {
    _kind = Kind::Note;
    setVoices(1);
    setVoiceConfig(VoiceConfig::Pitch);
    _midiOutputEnabled = false;
    _midiOutput.clear();
    _routed.fill(0);
    gen_random_init(&_random);
    gen_cc_init(&_cc);
    _fxSource.clear();
    _fxHold = false;

    for (auto &sequence : _sequences) {
        sequence.clear();
    }
}

void GenTrack::gateOutputName(int index, StringBuilder &str) const {
    if (_kind == Kind::CC) {
        str("-");
        return;
    }
    str("Gate%d", (index % _voices) + 1);
}

void GenTrack::cvOutputName(int index, StringBuilder &str) const {
    if (_kind == Kind::CC) {
        str("Knob%d", (index % KnobCount) + 1);
        return;
    }
    int signalCount = voiceSignalCount();
    index %= _voices * signalCount;
    int voiceIndex = index % _voices;
    int signalIndex = index / _voices;
    if (signalIndex == 0) {
        str("V/Oct%d", voiceIndex + 1);
    } else {
        str("Vel%d", voiceIndex + 1);
    }
}

void GenTrack::write(VersionedSerializedWriter &writer) const {
    writer.write(_voices);
    writer.write(_voiceConfig);
    writer.write(_midiOutputEnabled);
    _midiOutput.write(writer);
    writer.write(uint16_t(sizeof(_random)));
    writer.write(&_random, sizeof(_random));
    writer.write(_kind);
    writer.write(uint16_t(sizeof(_cc)));
    writer.write(&_cc, sizeof(_cc));
    _fxSource.write(writer);
    writer.write(_fxHold);
    writeArray(writer, _sequences);
}

// a libgen block with a 16-bit length: read if the length matches, else
// skipped (other layout)
static bool readBlock(VersionedSerializedReader &reader, void *data, size_t len) {
    uint16_t size = 0;
    reader.read(size);
    if (size == len) {
        reader.read(data, len, 0);
        return true;
    }
    uint8_t skip;
    for (int i = 0; i < size; ++i) {
        reader.read(skip);
    }
    return false;
}

// a libgen block that may be shorter than the struct (an older version):
// reads up to len bytes, skips the rest; returns the bytes read
static size_t readBlockUpTo(VersionedSerializedReader &reader, void *data, size_t len) {
    uint16_t size = 0;
    reader.read(size);
    size_t n = size < len ? size : len;
    reader.read(data, n, 0);
    uint8_t skip;
    for (size_t i = n; i < size; ++i) {
        reader.read(skip);
    }
    return n;
}

void GenTrack::read(VersionedSerializedReader &reader) {
    reader.read(_voices, ProjectVersion::Version33);
    reader.read(_voiceConfig, ProjectVersion::Version33);
    reader.read(_midiOutputEnabled, ProjectVersion::Version33);
    if (reader.dataVersion() >= ProjectVersion::Version33) {
        _midiOutput.read(reader);
    }
    setVoices(_voices);
    setVoiceConfig(_voiceConfig);
    gen_random_init(&_random);
    if (reader.dataVersion() >= ProjectVersion::Version34) {
        // version 1 (14 lanes, before the channel lane): upgraded by
        // gen_random_sanitize(), the new lane starts off
        size_t n = readBlockUpTo(reader, &_random, sizeof(_random));
        if ((n == sizeof(_random) && _random.version == GEN_RANDOM_VERSION) ||
            (n == GEN_RANDOM_SIZE_V1 && _random.version == 1)) {
            gen_random_sanitize(&_random);
        } else {
            gen_random_init(&_random);
        }
    }
    _kind = Kind::Note;
    gen_cc_init(&_cc);
    _fxSource.clear();
    _fxHold = false;
    if (reader.dataVersion() >= ProjectVersion::Version35) {
        reader.read(_kind);
        setKind(_kind);
        readBlock(reader, &_cc, sizeof(_cc));
        if (_cc.version == GEN_CC_VERSION) {
            gen_cc_sanitize(&_cc);
        } else {
            gen_cc_init(&_cc);
        }
        _fxSource.read(reader);
        reader.read(_fxHold);
    }
    readArray(reader, _sequences);
}
