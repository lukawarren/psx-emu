#include "disc/disc.h"

namespace disc {
SubchannelQ Disc::getSubQ(Position pos) {
    TrackType type = read(pos).second;
    int track = getTrackByPosition(pos);
    auto posInTrack = pos - getTrackStart(track);

    return SubchannelQ::generateForPosition(track, pos, posInTrack, type == TrackType::AUDIO);
}
}  // namespace disc
