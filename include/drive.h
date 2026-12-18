#pragma once
#include <memory>
#include "cdrom.h"

class Drive
{
public:
    Drive();

    bool clock();
    u8 read(const u32 address);
    void write(const u32 address, const u8 value);

private:
    std::unique_ptr<device::cdrom::CDROM> cdrom;
    bool pending_interrupt = false;
};
