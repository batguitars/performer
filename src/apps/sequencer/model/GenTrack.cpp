#include "GenTrack.h"
#include "ProjectVersion.h"

void GenTrack::clear() {
    for (auto &sequence : _sequences) {
        sequence.clear();
    }
}

void GenTrack::write(VersionedSerializedWriter &writer) const {
    writeArray(writer, _sequences);
}

void GenTrack::read(VersionedSerializedReader &reader) {
    readArray(reader, _sequences);
}
