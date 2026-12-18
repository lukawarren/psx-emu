#include "bus.h"
#include "cpu.h"
#include "io.h"

#define WITHIN(base, size) (physical_address >= base && physical_address < base + size)

Bus::Bus(CPU& cpu, const std::string& bios_path) : cpu(cpu)
{
    read_file(bios, 512 * 1024, bios_path);
}

void Bus::clock()
{
    clock_timers();

    if (drive.clock())
        fire_interrupt(Interrupt::CDROM);

    if (controller.step())
        fire_interrupt(Interrupt::ControllerAndMemoryCard);

    // TODO: analyse priorities if multiple DMA channels are due
    //       (on a tie, take 0 as lowest and 6 as highest priority)

    // DMA has 0 as lowest priority, 6 as highest - TODO: sort by get_dma_priority(n) first
    int pending_channel = -1;
    for (int i = 6; i >= 0; i--)
    {
        if (get_dma_master_enable((u8)i) &&
            DMAChannelControl::transfer_due(dma_channel_control_channel[(u32)i]))
        {
            pending_channel = i;
            break;
        }
    }

    if (pending_channel != -1)
    {
        initialise_dma(
            (DMAChannel)pending_channel,
            DMAChannelControl(dma_channel_control_channel[(u32)pending_channel], (u8)pending_channel)
        );
    }
}

void Bus::on_vblank()
{
    if (timer_counter_mode_1.synchronisation_enable)
    {
        using SM = TimerCounterMode<1>::SynchronisationMode;
        if (timer_counter_mode_1.synchronisation_mode == SM::ResetCounterToZeroAtVBlanks ||
            timer_counter_mode_1.synchronisation_mode == SM::ResetCounterToZeroAtVBlanksAndPauseOutsideVBlanks)
            timer_1 = 0;
        else if (timer_counter_mode_1.synchronisation_mode == SM::PauseUntilVBlankThenSwitchToFreeRun)
            timer_counter_mode_1.paused = false;
    }

    fire_interrupt(Interrupt::VBlank);
}

void Bus::sideload_exe(const std::string& path)
{
    const u8* exe = read_file(path);

    const uint32_t initial_pc =
        (u32)(exe[0x10]) |
        ((u32)(exe[0x11]) << 8) |
        ((u32)(exe[0x12]) << 16) |
        ((u32)(exe[0x13]) << 24);

    const uint32_t initial_r28 =
        (u32)(exe[0x14]) |
        ((u32)(exe[0x15]) << 8) |
        ((u32)(exe[0x16]) << 16) |
        ((u32)(exe[0x17]) << 24);

    const uint32_t exe_ram_addr =
        ((u32)(exe[0x18]) |
        ((u32)(exe[0x19]) << 8) |
        ((u32)(exe[0x1A]) << 16) |
        ((u32)(exe[0x1B]) << 24)) & 0x1FFFFF;

    const uint32_t exe_size_2kb =
        (u32)(exe[0x1C]) |
        ((u32)(exe[0x1D]) << 8) |
        ((u32)(exe[0x1E]) << 16) |
        ((u32)(exe[0x1F]) << 24);

    const uint32_t initial_sp =
        (u32)(exe[0x30]) |
        ((u32)(exe[0x31]) << 8) |
        ((u32)(exe[0x32]) << 16) |
        ((u32)(exe[0x33]) << 24);

    memcpy(ram + exe_ram_addr, &exe[2048], exe_size_2kb);
    cpu.configure_from_exe(initial_r28, initial_sp, initial_pc);

    delete[] exe;
}

u8 Bus::read_u8(const u32 address)
{
    const u32 physical_address = get_physical_address(address);
    if (u8* ptr = get_bank_address(physical_address))
        return *ptr;

    // Expansion 1
    if (WITHIN(0x1F000000, 8192 * 1024))
        return 0xff;

    // Expansion 2
    if (WITHIN(0x1F802000, 8 * 1024))
        return 0xff;

    // CD-ROM
    if (WITHIN(0x1F801800, 4))
        return drive.read(physical_address - 0x1F801800);

    // I/O
    if (WITHIN(0x1F801000, 4096))
        return io_read_u8(physical_address);

    dbg("TODO: unknown bus read", dbg::hex(address), dbg::hex(physical_address));
    return 0xff;
}

u16 Bus::read_u16(const u32 address)
{
    const u32 physical_address = get_physical_address(address);
    if (u8* ptr = get_bank_address(physical_address))
        return (u32)ptr[0] | ((u32)ptr[1] << 8);

    // I/O
    if (WITHIN(0x1F801000, 4096) || address == 0xFFFE0130)
        return io_read_u16(physical_address);

    dbg("TODO: unknown bus read", dbg::hex(address), dbg::hex(physical_address));
    return 0xff;
}

u32 Bus::read_u32(const u32 address)
{
    const u32 physical_address = get_physical_address(address);
    if (u8* ptr = get_bank_address(physical_address))
        return (u32)ptr[0] | ((u32)ptr[1] << 8) | ((u32)ptr[2] << 16) | ((u32)ptr[3] << 24);

    // I/O
    if (WITHIN(0x1F801000, 4096) || address == 0xFFFE0130)
        return io_read_u32(physical_address);

    dbg("TODO: unknown bus read", dbg::hex(address), dbg::hex(physical_address));
    return 0xff;
}

void Bus::write_u8(const u32 address, const u8 value)
{
    const u32 physical_address = get_physical_address(address);

    // Main RAM
    if (physical_address < 2048 * 1024)
    {
        ram[physical_address] = value;
        return;
    }

    // Scratchpad
    if (physical_address >= 0x1F800000 && physical_address < 0x1F800000 + 1024)
    {
        scratchpad[physical_address - 0x1F800000] = value;
        return;
    }

    // Expansion 1
    if (WITHIN(0x1F000000, 8192 * 1024))
        return;

    // Expansion 2
    if (WITHIN(0x1F802000, 8 * 1024))
        return;

    // BIOS ROM
    if (WITHIN(0x1FC00000, 4096 * 1024))
        return;

    // CD-ROM
    if (WITHIN(0x1F801800, 4))
    {
        drive.write(physical_address - 0x1F801800, value);
        return;
    }

    // I/O
    if (WITHIN(0x1F801000, 4096))
    {
        io_write_u8(physical_address, value);
        return;
    }

    dbg("TODO: unknown bus write", dbg::hex(address), dbg::hex(value));
}

void Bus::write_u16(const u32 address, const u16 value)
{
    const u32 physical_address = get_physical_address(address);

    // I/O
    if (WITHIN(0x1F801000, 4096))
    {
        io_write_u32(physical_address, value);
        return;
    }

    write_u8(physical_address + 0, (u8)(value >> 0));
    write_u8(physical_address + 1, (u8)(value >> 8));
}

void Bus::write_u32(const u32 address, const u32 value)
{
    const u32 physical_address = get_physical_address(address);

    // I/O
    if (WITHIN(0x1F801000, 4096) || physical_address == 0xFFFE0130)
    {
        io_write_u32(physical_address, value);
        return;
    }

    write_u8(physical_address + 0, (u8)(value >> 0));
    write_u8(physical_address + 1, (u8)(value >> 8));
    write_u8(physical_address + 2, (u8)(value >> 16));
    write_u8(physical_address + 3, (u8)(value >> 24));
}

u8 Bus::io_read_u8(const u32 address)
{
    if (address >= Controller::base_address && address < Controller::end_address)
        return controller.read8(address);

    if (address >= SPU::base_address && address < SPU::end_address)
        return spu_io_read8(address);

    // Fall back to aligned 16-bit read
    const u32 aligned = address & ~1U;
    const u16 value = io_read_u16(aligned);
    return (address & 1) ? (u8)(value >> 8) : (u8)value;
}

u16 Bus::io_read_u16(const u32 address)
{
    if (address >= Controller::base_address && address < Controller::end_address)
        return controller.read16(address);

    if (address >= SPU::base_address && address < SPU::end_address)
        return spu_io_read16(address);

    // I_STAT
    if (address == 0x1F801070)
        return (u16)i_stat;

    // I_MASK
    if (address == 0x1F801074)
        return (u16)i_mask;

    // Timer values
    if (address == 0x1F801100) return timer_0;
    if (address == 0x1F801110) return timer_1;
    if (address == 0x1F801120) return timer_2;

    // Timer counter modes
    if (address == 0x1F801104) return timer_counter_mode_0.read();
    if (address == 0x1F801114) return timer_counter_mode_1.read();
    if (address == 0x1F801124) return timer_counter_mode_2.read();

    // Timer targets
    if (address == 0x1F801108) return timer_0_target;
    if (address == 0x1F801118) return timer_1_target;
    if (address == 0x1F801128) return timer_2_target;

    dbg("TODO: unrecognised I/O read", dbg::hex(address));
    return 0xff;
}

u32 Bus::io_read_u32(const u32 address)
{
    if (address >= Controller::base_address && address < Controller::end_address)
        return controller.read32(address);

    if (address >= SPU::base_address && address < SPU::end_address)
        return spu_io_read32(address);

    // I_STAT
    if (address == 0x1F801070)
        return i_stat;

    // I_MASK
    if (address == 0x1F801074)
        return i_mask;

    // Timer values
    if (address == 0x1F801100) return timer_0;
    if (address == 0x1F801110) return timer_1;
    if (address == 0x1F801120) return timer_2;

    // Timer counter modes
    if (address == 0x1F801104) return timer_counter_mode_0.read();
    if (address == 0x1F801114) return timer_counter_mode_1.read();
    if (address == 0x1F801124) return timer_counter_mode_2.read();

    // Timer targets
    if (address == 0x1F801108) return timer_0_target;
    if (address == 0x1F801118) return timer_1_target;
    if (address == 0x1F801128) return timer_2_target;

    // DMA control
    if (address == 0x1F8010F0)
        return dma_control;

    // DMA interrupt
    if (address == 0x1F8010F4)
    {
        const bool master_enable = (dma_interrupt & (1U << 23)) != 0;
        const bool master_flag = ((dma_interrupt & 0x7F000000) != 0) && master_enable;
        return (dma_interrupt & ~(1U << 31)) | ((u32)master_flag << 31);
    }

    // GPU
    if (address == 0x1F801810) return gpu.get_gpu_read();
    if (address == 0x1F801814) return gpu.get_gpu_stat();

    // DMA channels
    if (address >= 0x1F801080 && address <= 0x1F8010E8)
    {
        const u32 offset = address & 0xF;
        const u32 channel = ((address & 0xF0) >> 4) - 0x8;

        switch (offset)
        {
            case 0: return dma_base_address_channel[channel];
            case 4: return dma_block_control_channel[channel];
            case 8: return dma_channel_control_channel[channel];
        }

        return 0;
    }

    dbg("TODO: unrecognised I/O read", dbg::hex(address));
    return 0xff;
}

void Bus::io_write_u8(const u32 address, const u8 value)
{
    if (address >= Controller::base_address && address < Controller::end_address)
    {
        controller.write8(address, value);
        return;
    }

    if (address >= SPU::base_address && address < SPU::end_address)
    {
        spu_io_write8(address, value);
        return;
    }

    // Handle timer/reset etc via aligned 16-bit write
    const u32 aligned = address & ~1U;
    u16 current = io_read_u16(aligned);
    if (address & 1)
        current = (u16)((current & 0x00FF) | (value << 8));
    else
        current = (u16)((current & 0xFF00) | value);
    io_write_u32(aligned, current);
}

void Bus::io_write_u16(const u32 address, const u16 value)
{
    if (address >= Controller::base_address && address < Controller::end_address)
    {
        controller.write16(address, value);
        return;
    }

    if (address >= SPU::base_address && address < SPU::end_address)
    {
        spu_io_write16(address, value);
        return;
    }

    // I_STAT - NOTE: writing is to "acknowledge" (i.e. set to 0)
    if (address == 0x1F801070)
    {
        i_stat &= value;
        return;
    }

    // I_MASK
    if (address == 0x1F801074)
    {
        i_mask = value;
        return;
    }

    // Timer values
    if (address == 0x1F801100) { timer_0 = value; return; }
    if (address == 0x1F801110) { timer_1 = value; return; }
    if (address == 0x1F801120) { timer_2 = value; return; }

    // Timer counter modes
    if (address == 0x1F801104)
    {
        timer_counter_mode_0.write(value);
        timer_0 = 0;
        return;
    }
    if (address == 0x1F801114)
    {
        timer_counter_mode_1.write(value);
        timer_1 = 0;
        return;
    }
    if (address == 0x1F801124)
    {
        timer_counter_mode_2.write(value);
        timer_2 = 0;
        return;
    }

    // Timer targets
    if (address == 0x1F801108) { timer_0_target = value; return; }
    if (address == 0x1F801118) { timer_1_target = value; return; }
    if (address == 0x1F801128) { timer_2_target = value; return; }

    dbg("TODO: unrecognised I/O write", dbg::hex(address), dbg::hex(value));
}

void Bus::io_write_u32(const u32 address, const u32 value)
{
    if (address >= Controller::base_address && address < Controller::end_address)
    {
        controller.write32(address, value);
        return;
    }

    if (address >= SPU::base_address && address < SPU::end_address)
    {
        spu_io_write32(address, value);
        return;
    }

    // BIOS ROM delay / size
    if (address == 0x1f801010) return;

    // RAM_SIZE
    if (address == 0x1F801060) return;

    // For COM
    if (address == 0x1F801020) return;

    // Expansion 1 base address
    if (address == 0x1F801000) return;

    // Expansion 2 base address
    if (address == 0x1F801004) return;

    // Expansion 1 delay / size
    if (address == 0x1F801008) return;

    // Expansion 2 delay / size
    if (address == 0x1F80101C) return;

    // Expansion 3 delay / size
    if (address == 0x1F80100C) return;

    // SPU delay / size
    if (address == 0x1F801014) return;

    // CDROM delay / size
    if (address == 0x1F801018) return;

    // Cache configuration register (TODO)
    if (address == 0xFFFE0130)
        return;

    // I_STAT - NOTE: writing is to "acknowledge"
    if (address == 0x1F801070)
    {
        i_stat &= value;
        return;
    }

    // I_MASK
    if (address == 0x1F801074)
    {
        i_mask = value;
        return;
    }

    // Timer values
    if (address == 0x1F801100) { timer_0 = (u16)value; return; }
    if (address == 0x1F801110) { timer_1 = (u16)value; return; }
    if (address == 0x1F801120) { timer_2 = (u16)value; return; }

    // Timer counter modes
    if (address == 0x1F801104)
    {
        timer_counter_mode_0.write((u16)value);
        timer_0 = 0;
        return;
    }
    if (address == 0x1F801114)
    {
        timer_counter_mode_1.write((u16)value);
        timer_1 = 0;
        return;
    }
    if (address == 0x1F801124)
    {
        timer_counter_mode_2.write((u16)value);
        timer_2 = 0;
        return;
    }

    // Timer targets
    if (address == 0x1F801108) { timer_0_target = (u16)value; return; }
    if (address == 0x1F801118) { timer_1_target = (u16)value; return; }
    if (address == 0x1F801128) { timer_2_target = (u16)value; return; }

    // DMA control
    if (address == 0x1F8010F0)
    {
        dma_control = value;
        return;
    }

    // DMA interrupt (DICR)
    if (address == 0x1F8010F4)
    {
        // Bits 15 (force IRQ) and 16-23 (channel enables + master enable) are
        // writable. Writing a 1 to bits 24-30 acknowledges/clears the flags.
        const u32 config = value & 0x00FF8000;
        const u32 cleared_flags = dma_interrupt & 0x7F000000;
        const u32 flags = cleared_flags & ~(value & 0x7F000000);
        dma_interrupt = config | flags;

        const bool master_enable = (dma_interrupt & (1U << 23)) != 0;
        const bool master_flag = ((dma_interrupt & 0x7F000000) != 0) && master_enable;
        if (master_flag) dma_interrupt |= (1U << 31);
        if (value & (1U << 15))
            fire_interrupt(Interrupt::DMA);
        return;
    }

    // DMA channels
    if (address >= 0x1F801080 && address <= 0x1F8010E8)
    {
        const u32 offset = address & 0xF;
        const u32 channel = ((address & 0xF0) >> 4) - 0x8;

        switch (offset)
        {
            case 0: dma_base_address_channel[channel] = value; break;
            case 4: dma_block_control_channel[channel] = value; break;
            case 8: dma_channel_control_channel[channel] = value; break;
        }

        return;
    }

    // GPU
    if (address == 0x1F801810) { gpu.send_gp0_command(value); return; }
    if (address == 0x1F801814) { gpu.send_gp1_command(value); return; }

    dbg("TODO: unrecognised I/O write", dbg::hex(address), dbg::hex(value));
}

u8 Bus::spu_io_read8(const u32 address)
{
    const u8 value = spu.read8(address);
    if (spu.take_interrupt())
        fire_interrupt(Interrupt::SPU);
    return value;
}

u16 Bus::spu_io_read16(const u32 address)
{
    const u16 value = spu.read16(address);
    if (spu.take_interrupt())
        fire_interrupt(Interrupt::SPU);
    return value;
}

u32 Bus::spu_io_read32(const u32 address)
{
    const u32 value = spu.read32(address);
    if (spu.take_interrupt())
        fire_interrupt(Interrupt::SPU);
    return value;
}

void Bus::spu_io_write8(const u32 address, const u8 value)
{
    spu.write8(address, value);
    if (spu.take_interrupt())
        fire_interrupt(Interrupt::SPU);
}

void Bus::spu_io_write16(const u32 address, const u16 value)
{
    spu.write16(address, value);
    if (spu.take_interrupt())
        fire_interrupt(Interrupt::SPU);
}

void Bus::spu_io_write32(const u32 address, const u32 value)
{
    spu.write32(address, value);
    if (spu.take_interrupt())
        fire_interrupt(Interrupt::SPU);
}

u8 Bus::spu_io_read_fifo()
{
    const u8 value = spu.read_fifo();
    if (spu.take_interrupt())
        fire_interrupt(Interrupt::SPU);
    return value;
}

void Bus::spu_io_write_fifo(const u8 value)
{
    spu.write_fifo(value);
    if (spu.take_interrupt())
        fire_interrupt(Interrupt::SPU);
}

u8* Bus::get_bank_address(const u32 physical_address)
{
    // Main RAM
    if (physical_address < 2 * 1024 * 1024)
        return &ram[physical_address];

    // BIOS ROM
    if (physical_address >= 0x1FC00000 && physical_address < 0x1FC00000 + 512 * 1024)
        return &bios[physical_address & 0x3FFFFF];

    // Scratchpad
    if (physical_address >= 0x1F800000 && physical_address < 0x1F800000 + 1024)
        return &scratchpad[physical_address - 0x1F800000];

    return nullptr;
}

u32 Bus::get_physical_address(const u32 address) const
{
    const static u32 region_mask[8] {
        // KUSEG: 2048MB
        0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF , 0xFFFFFFFF,
        // KSEG0: 512MB
        0x7FFFFFFF ,
        // KSEG1: 512MB
        0x1FFFFFFF ,
        // KSEG2: 1024MB
        0xFFFFFFFF, 0xFFFFFFFF
    };

    return address & region_mask[address >> 29];
}

void Bus::initialise_dma(const DMAChannel channel, const DMAChannelControl control)
{
    switch (control.transfer_mode)
    {
        case DMAChannelControl::TransferMode::Burst: dma_burst(channel, control); break;
        case DMAChannelControl::TransferMode::LinkedList: dma_linked_list(channel, control); break;
        case DMAChannelControl::TransferMode::Slice: dma_slice(channel, control); break;
    }

    // Mark DMA as finished
    dma_channel_control_channel[(u32)channel] = DMAChannelControl::with_transfer_finished(
        dma_channel_control_channel[(u32)channel]
    );

    // Raise DMA interrupt if this channel's DICR enable is set.
    const u32 ch = (u32)channel;
    if (dma_interrupt & (1U << (16 + ch)))
    {
        dma_interrupt |= (1U << (24 + ch));
        const bool master_enable = (dma_interrupt & (1U << 23)) != 0;
        const bool master_flag = ((dma_interrupt & 0x7F000000) != 0) && master_enable;
        dma_interrupt = (dma_interrupt & ~(1U << 31)) | ((u32)master_flag << 31);
        if (master_flag || (dma_interrupt & (1U << 15)))
            fire_interrupt(Interrupt::DMA);
    }
}

void Bus::dma_slice(const DMAChannel channel, const DMAChannelControl control)
{
    const u32 n = (u32)channel;
    const u32 block_size = dma_block_control_channel[n] & 0xFFFF;
    const u32 blocks = dma_block_control_channel[n] >> 16;
    const u64 length = blocks * block_size;

    // Sanitise address (let RAM wrap around)
    const u32 address = dma_base_address_channel[n] & 0x1FFFFC;

    // Meant to pass N blocks, block by block, to device
    // TODO: if block_size > length device can take, presumably drop
    // TODO: respect DREQ
    if (channel == DMAChannel::GPU && control.transfer_direction_is_to_device)
    {
        for (u64 i = 0; i < length; i++)
            gpu.dma_send(read_u32((u32)(address + i * 4)));
    }
    else if (channel == DMAChannel::SPU)
    {
        u32 addr = address;
        for (u64 i = 0; i < length; i++)
        {
            if (control.transfer_direction_is_to_device)
            {
                u32 data = read_u32(addr & 0x1FFFFC);
                for (int b = 0; b < 4; b++)
                    spu_io_write_fifo((u8)(data >> (b * 8)));
            }
            else
            {
                u32 data = 0;
                for (int b = 0; b < 4; b++)
                    data |= (u32)spu_io_read_fifo() << (b * 8);
                write_u32(addr & 0x1FFFFC, data);
            }
            if (control.madr_increment_per_step) addr -= 4; else addr += 4;
        }
    }
    else
    {
        dbg("TODO: unsupported DMA configuration", n, control.transfer_direction_is_to_device);
        exit(1);
    }

    // Set amount of blocks remaining to 0 in block control register
    dma_block_control_channel[n] &= 0x0000FFFF;

    // Set relevant MADR to the end marker
    dma_base_address_channel[n] = 0xFFFFFF;
}

void Bus::dma_linked_list(const DMAChannel channel, const DMAChannelControl control)
{
    // Sanitise address (let RAM wrap around)
    u32 header_address = dma_base_address_channel[(u32)channel] & 0x1FFFFC;

    while (true)
    {
        // Linked list DMA - parse header
        const u32 header = read_u32(header_address);
        const u32 next_node_address = header & 0b111111111111111111111111;
        const u32 extra_words = header >> 24;
        const bool is_end_marker = next_node_address == 0xFFFFFF;

        if (channel == DMAChannel::GPU && control.transfer_direction_is_to_device)
        {
            for (u32 i = 0; i < extra_words; i++)
                gpu.dma_send(read_u32(header_address + (i + 1) * 4));
        }
        else
        {
            dbg("TODO: unsupported DMA configuration", (u32)channel, control.transfer_direction_is_to_device);
            exit(1);
        }

        if (is_end_marker)
            break;

        header_address = next_node_address;
    }
}

void Bus::dma_burst(const DMAChannel channel, const DMAChannelControl control)
{
    // TODO: respect DREQ - right now just assume the target is ready
    const u32 n = (u32)channel;

    if (control.burst_mode_enables_chopping)
    {
        dbg("TODO: burst mode wants to support chopping + update MADR");
        exit(1);
    }

    if (channel != DMAChannel::SPU && control.transfer_direction_is_to_device)
    {
        dbg("TODO: unsupported DMA configuration (RAM to device)");
        exit(1);
    }

    u32 address = dma_base_address_channel[n];
    u32 words = dma_block_control_channel[n] & 0xFFFF;
    if (words == 0) words = 0x10000;

    while (words > 0)
    {
        // Sanitise address (let RAM wrap around)
        const u32 addr = address & 0x1FFFFC;

        if (channel == DMAChannel::OTC)
        {
            // Last entry table marker, else pointer to previous entry
            if (words == 1) write_u32(addr, 0xFFFFFF);
            else write_u32(addr, (address - 4) & 0x1FFFFF);
        }
        else if (channel == DMAChannel::CDROM)
        {
            // Read from RDDATA - CDROM bus is only 8 bits wide; bus handles conversion
            u32 data = 0;
            data |= (u32)(drive.read(2) << 0);
            data |= (u32)(drive.read(2) << 8);
            data |= (u32)(drive.read(2) << 16);
            data |= (u32)(drive.read(2) << 24);
            write_u32(addr, data);
        }
        else if (channel == DMAChannel::SPU)
        {
            if (control.transfer_direction_is_to_device)
            {
                u32 data = read_u32(addr);
                for (int b = 0; b < 4; b++)
                    spu_io_write_fifo((u8)(data >> (b * 8)));
            }
            else
            {
                u32 data = 0;
                for (int b = 0; b < 4; b++)
                    data |= (u32)spu_io_read_fifo() << (b * 8);
                write_u32(addr, data);
            }
        }
        else
        {
            dbg("TODO: unsupported DMA channel", n);
            exit(1);
        }

        if (control.madr_increment_per_step) address -= 4; else address += 4;
        words -= 1;
    }

    // Set relevant MADR to the end marker
    dma_base_address_channel[n] = 0xFFFFFF;
}

template <int i>
static void timer_raise_irq(TimerCounterMode<i>& mode, Bus& bus, const u32 which)
{
    if (!mode.fire_irq_repeatedly && mode.irq_fired) return;
    mode.irq_fired = true;

    if (mode.irq_toggle_mode)
    {
        mode.interrupt_request_inverted = !mode.interrupt_request_inverted;
        if (!mode.interrupt_request_inverted)
            bus.fire_interrupt((Interrupt)(4 + which));
    }
    else
    {
        mode.interrupt_request_inverted = false;
        bus.fire_interrupt((Interrupt)(4 + which));
    }
}

template <int i>
static void timer_advance(
    u16& timer,
    const u16& target,
    TimerCounterMode<i>& mode,
    const u32 ticks,
    Bus& bus,
    const u32 which
)
{
    if (ticks == 0) return;

    if (mode.paused) return;

    u64 value = (u64)timer + ticks;
    const bool hit_target = (target != 0 && value >= target);
    const bool hit_max = (value > 0xFFFF);

    if (hit_target)
    {
        mode.reached_target_value = true;
        if (mode.irq_on_target_reached)
            timer_raise_irq<i>(mode, bus, which);
    }
    if (hit_max)
    {
        mode.reached_max_value = true;
        if (mode.irq_on_max_value_reached)
            timer_raise_irq<i>(mode, bus, which);
    }

    if (hit_target && mode.reset_counter_after_target)
        value = 0;
    else if (value > 0xFFFF)
        value &= 0xFFFF;

    timer = (u16)value;
}

void Bus::clock_timers()
{
    // Bus::clock() is called once per CPU instruction, which is assumed to be
    // ~2 CPU cycles (see main.cpp).
    constexpr u32 cycles = 2;
    constexpr u32 cycles_per_scanline = 2172;

    static u32 hline_accum = 0;
    static u32 t0_dot_accum = 0;
    static u32 t2_div8_accum = 0;

    // Timer 0: System Clock or Dot Clock (GPU clock = 11/7 CPU clock)
    if (timer_counter_mode_0.clock_source == TimerCounterMode<0>::ClockSource::DotClock)
    {
        t0_dot_accum += cycles * 11;
        const u32 ticks = t0_dot_accum / 7;
        t0_dot_accum %= 7;
        timer_advance<0>(timer_0, timer_0_target, timer_counter_mode_0, ticks, *this, 0);
    }
    else
    {
        timer_advance<0>(timer_0, timer_0_target, timer_counter_mode_0, cycles, *this, 0);
    }

    // Timer 1: System Clock or HBlank
    if (timer_counter_mode_1.clock_source == TimerCounterMode<1>::ClockSource::HBlank)
    {
        hline_accum += cycles;
        if (hline_accum >= cycles_per_scanline)
        {
            hline_accum -= cycles_per_scanline;
            if (timer_counter_mode_0.synchronisation_enable)
            {
                using SM0 = TimerCounterMode<0>::SynchronisationMode;
                if (timer_counter_mode_0.synchronisation_mode == SM0::ResetCounterToZeroAtHBlanks ||
                    timer_counter_mode_0.synchronisation_mode == SM0::ResetCounterToZeroAtHBlanksAndPauseOutsideHBlanks)
                    timer_0 = 0;
                else if (timer_counter_mode_0.synchronisation_mode == SM0::PauseUntilHBlankThenSwitchToFreeRun)
                    timer_counter_mode_0.paused = false;
            }
            timer_advance<1>(timer_1, timer_1_target, timer_counter_mode_1, 1, *this, 1);
        }
    }
    else
    {
        timer_advance<1>(timer_1, timer_1_target, timer_counter_mode_1, cycles, *this, 1);
    }

    // Timer 2: System Clock or System Clock / 8
    if (timer_counter_mode_2.clock_source == TimerCounterMode<2>::ClockSource::SystemClockOverEight)
    {
        t2_div8_accum += cycles;
        if (t2_div8_accum >= 8)
        {
            const u32 ticks = t2_div8_accum / 8;
            t2_div8_accum %= 8;
            timer_advance<2>(timer_2, timer_2_target, timer_counter_mode_2, ticks, *this, 2);
        }
    }
    else
    {
        timer_advance<2>(timer_2, timer_2_target, timer_counter_mode_2, cycles, *this, 2);
    }
}
