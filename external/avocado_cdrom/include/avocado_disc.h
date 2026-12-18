#pragma once
#include "disc/disc.h"

// Minimal disc::Disc backed by a raw 2352-byte/sector BIN image with a single
// data track (the same layout the emulator's Cue wrapper assumes).
class AvocadoCueDisc : public disc::Disc {
public:
    explicit AvocadoCueDisc(const std::string& bin_path);
    ~AvocadoCueDisc() override;

    disc::Sector read(disc::Position pos) override;
    std::string getFile() const override { return path; }
    size_t getTrackCount() const override { return sectors > 0 ? 1 : 0; }
    int getTrackByPosition(disc::Position pos) const override;
    disc::Position getTrackBegin(int track) const override;
    disc::Position getTrackStart(int track) const override;
    disc::Position getTrackLength(int track) const override;
    disc::Position getDiskSize() const override;

private:
    static constexpr int sector_size = 2352;
    static constexpr int pregap_sectors = 150; // 00:02:00

    std::string path;
    int fd = -1;
    size_t sectors = 0;
};
