#pragma once

#include "Config.h"
#include "Types.h"
#include "GenSequence.h"
#include "Serialize.h"

#include <array>

// Track mode "Gen": a live algorithmic generator (libgen) per pattern.
class GenTrack {
public:
    //----------------------------------------
    // Types
    //----------------------------------------

    typedef std::array<GenSequence, CONFIG_PATTERN_COUNT + CONFIG_SNAPSHOT_COUNT> GenSequenceArray;

    //----------------------------------------
    // Properties
    //----------------------------------------

    // sequences

    const GenSequenceArray &sequences() const { return _sequences; }
          GenSequenceArray &sequences()       { return _sequences; }

    const GenSequence &sequence(int index) const { return _sequences[index]; }
          GenSequence &sequence(int index)       { return _sequences[index]; }

    //----------------------------------------
    // Methods
    //----------------------------------------

    GenTrack() { clear(); }

    void clear();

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

    GenSequenceArray _sequences;

    friend class Track;
};
