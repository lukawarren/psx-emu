#include "avocado_disc.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <stdexcept>

AvocadoCueDisc::AvocadoCueDisc(const std::string& bin_path) : path(bin_path) {
    fd = open(bin_path.c_str(), O_RDONLY);
    if (fd < 0) {
        throw std::runtime_error("failed to open disc image " + bin_path);
    }

    struct stat info {};
    if (fstat(fd, &info) < 0) {
        close(fd);
        fd = -1;
        throw std::runtime_error("failed to stat disc image " + bin_path);
    }

    sectors = static_cast<size_t>(info.st_size) / sector_size;
}

AvocadoCueDisc::~AvocadoCueDisc() {
    if (fd >= 0) close(fd);
}

int AvocadoCueDisc::getTrackByPosition(disc::Position pos) const {
    const int lba = pos.toLba();
    if (lba >= pregap_sectors && lba < pregap_sectors + static_cast<int>(sectors)) return 0;
    return -1;
}

disc::Position AvocadoCueDisc::getTrackBegin(int track) const {
    if (track != 0) return disc::Position(0, 0, 0);
    return disc::Position::fromLba(pregap_sectors);
}

disc::Position AvocadoCueDisc::getTrackStart(int track) const {
    return getTrackBegin(track);
}

disc::Position AvocadoCueDisc::getTrackLength(int track) const {
    if (track != 0) return disc::Position(0, 0, 0);
    return disc::Position::fromLba(sectors);
}

disc::Position AvocadoCueDisc::getDiskSize() const {
    return disc::Position::fromLba(pregap_sectors + static_cast<int>(sectors));
}

disc::Sector AvocadoCueDisc::read(disc::Position pos) {
    std::vector<uint8_t> buffer(sector_size, 0);
    const int lba = pos.toLba();
    if (lba < pregap_sectors || lba >= pregap_sectors + static_cast<int>(sectors)) {
        return std::make_pair(std::move(buffer), disc::TrackType::INVALID);
    }

    const off_t offset = static_cast<off_t>(lba - pregap_sectors) * sector_size;
    const ssize_t n = pread(fd, buffer.data(), sector_size, offset);
    if (n < 0) {
        return std::make_pair(std::move(buffer), disc::TrackType::INVALID);
    }
    return std::make_pair(std::move(buffer), disc::TrackType::DATA);
}
