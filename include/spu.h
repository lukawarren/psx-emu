#pragma once

class SPU
{
public:
    static constexpr u32 base_address = 0x1F801C00;
    static constexpr u32 end_address = 0x1F802000;
    static constexpr u32 ram_size = 512 * 1024;

    u8 read8(const u32 address);
    u16 read16(const u32 address);
    u32 read32(const u32 address);
    void write8(const u32 address, const u8 value);
    void write16(const u32 address, const u16 value);
    void write32(const u32 address, const u32 value);

    u8 read_fifo();
    void write_fifo(const u8 value);

    bool take_interrupt();

private:
    u8 regs[0x400] = {};
    u8 ram[ram_size] = {};
    u16 control = 0;
    u16 status = 0;
    u16 data_address = 0;
    u32 current_data_address = 0;
    u16 irq_address = 0;
    bool irq_pending = false;
};
