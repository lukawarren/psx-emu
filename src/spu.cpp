#include "spu.h"

/*
    Stubbed out, messy, temporary implementation.
    Enough for Crash Bandicoot to boot to menu.
*/

u8 SPU::read8(const u32 address)
{
    if (address < base_address || address >= end_address)
        return 0;

    const u32 rel = address - base_address;

    if (rel == 0x1A8 || rel == 0x1A9) // Data FIFO
        return read_fifo();

    if (rel == 0x1AE || rel == 0x1AF) // SPUSTAT
    {
        const u16 stat = (u16)((status & 0xFFC0) | (control & 0x3F));
        return (u8)(rel & 1 ? stat >> 8 : stat);
    }
    if (rel == 0x1AA || rel == 0x1AB) // SPUCNT
        return (u8)(rel & 1 ? control >> 8 : control);
    if (rel == 0x1AC || rel == 0x1AD) // Transfer control
        return regs[rel];

    return regs[rel];
}

u16 SPU::read16(const u32 address)
{
    return (u16)((u16)read8(address) | ((u16)read8(address + 1) << 8));
}

u32 SPU::read32(const u32 address)
{
    return (u32)read8(address) |
        ((u32)read8(address + 1) << 8) |
        ((u32)read8(address + 2) << 16) |
        ((u32)read8(address + 3) << 24);
}

void SPU::write8(const u32 address, const u8 value)
{
    if (address < base_address || address >= end_address)
        return;

    const u32 rel = address - base_address;

    if (rel < 0x1A4 || rel > 0x1AD)
    {
        regs[rel] = value;
        return;
    }

    if (rel == 0x1A4 || rel == 0x1A5)
    {
        regs[rel] = value;
        irq_address = (u16)(regs[0x1A4] | (regs[0x1A5] << 8));
        return;
    }
    if (rel == 0x1A6 || rel == 0x1A7)
    {
        regs[rel] = value;
        data_address = (u16)(regs[0x1A6] | (regs[0x1A7] << 8));
        current_data_address = (u32)data_address * 8;
        return;
    }
    if (rel == 0x1A8 || rel == 0x1A9) // Data FIFO
    {
        write_fifo(value);
        return;
    }
    if (rel == 0x1AA || rel == 0x1AB) // SPUCNT
    {
        regs[rel] = value;
        control = (u16)(regs[0x1AA] | (regs[0x1AB] << 8));
        status = (u16)((status & ~0x3F) | (control & 0x3F));
        if (!(control & 0x40))
            status &= 0xFFBF;
        return;
    }
    if (rel == 0x1AC || rel == 0x1AD)
    {
        regs[rel] = value;
        return;
    }
    if (rel == 0x1AE || rel == 0x1AF)
        return; // status read-only
}

void SPU::write16(const u32 address, const u16 value)
{
    write8(address, (u8)value);
    write8(address + 1, (u8)(value >> 8));
}

void SPU::write32(const u32 address, const u32 value)
{
    write8(address, (u8)value);
    write8(address + 1, (u8)(value >> 8));
    write8(address + 2, (u8)(value >> 16));
    write8(address + 3, (u8)(value >> 24));
}

u8 SPU::read_fifo()
{
    if (current_data_address >= ram_size)
        current_data_address %= ram_size;

    const u8 value = ram[current_data_address++];
    if ((control & 0x40) && (current_data_address - 1) == (u32)irq_address * 8)
    {
        status |= 0x40;
        irq_pending = true;
    }
    return value;
}

void SPU::write_fifo(const u8 value)
{
    if (current_data_address >= ram_size)
        current_data_address %= ram_size;

    ram[current_data_address] = value;
    if ((control & 0x40) && current_data_address == (u32)irq_address * 8)
    {
        if (!(status & 0x40))
            irq_pending = true;
        status |= 0x40;
    }
    current_data_address++;
}

bool SPU::take_interrupt()
{
    const bool pending = irq_pending;
    irq_pending = false;
    return pending;
}
