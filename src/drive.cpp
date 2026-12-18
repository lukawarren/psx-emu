#include "drive.h"
#include "avocado_bridge.h"
#include "avocado_disc.h"

namespace avocado_bridge
{
    std::function<void()> trigger_cdrom_interrupt;
}

Drive::Drive() : cdrom(std::make_unique<device::cdrom::CDROM>())
{
    avocado_bridge::trigger_cdrom_interrupt = [this]() {
        pending_interrupt = true;
    };

    cdrom->setShell(true);
    cdrom->disc = std::make_unique<AvocadoCueDisc>(
        "/home/luka/src/luka/psx-emu/ROMs/Crash Bandicoot (USA).bin"
    );
    cdrom->setShell(false);
}

bool Drive::clock()
{
    // Bus::clock() is called once per CPU instruction (~2 CPU cycles).
    cdrom->step(2);

    // We don't synthesise audio yet; discard any decoded CDDA/XA samples.
    cdrom->audio.clear();

    const bool fired = pending_interrupt;
    pending_interrupt = false;
    return fired;
}

u8 Drive::read(const u32 address)
{
    if (address >= 4) return 0;
    return cdrom->read(address);
}

void Drive::write(const u32 address, const u8 value)
{
    if (address >= 4) return;
    cdrom->write(address, value);
}
