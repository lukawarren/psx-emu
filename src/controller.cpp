#include "controller.h"

/*
    Stubbed out, messy, temporary implementation.
    Enough for Crash Bandicoot to boot to menu.
*/

u8 Controller::read8(const u32 address)
{
    if (address < base_address || address >= end_address)
        return 0xff;

    if (address == base_address)
    {
        const u8 value = rx_data;
        rx_data = 0xff;
        rx_pending = false;
        return value;
    }

    if (address >= base_address + 4)
    {
        const u16 offset = (u16)(address - (base_address + 4));
        u16 value = 0;
        if (offset < 2)
        {
            const u16 status =
                (u8)(1 << 0) |
                (u8)(rx_pending << 1) |
                (u8)(1 << 2) |
                (u8)(ack << 7) |
                (u16)(irq << 9);
            value = (u16)(status >> (offset * 8));
        }
        else if (offset >= 4 && offset < 6)
            value = (u16)(mode >> ((offset - 4) * 8));
        else if (offset >= 6 && offset < 8)
            value = (u16)(control >> ((offset - 6) * 8));
        else if (offset >= 10 && offset < 12)
            value = (u16)(baud >> ((offset - 10) * 8));
        return (u8)value;
    }

    return 0xff;
}

u16 Controller::read16(const u32 address)
{
    return (u16)((u16)read8(address) | ((u16)read8(address + 1) << 8));
}

u32 Controller::read32(const u32 address)
{
    return (u32)read8(address) |
        ((u32)read8(address + 1) << 8) |
        ((u32)read8(address + 2) << 16) |
        ((u32)read8(address + 3) << 24);
}

void Controller::write8(const u32 address, const u8 value)
{
    if (address == base_address)
    {
        handle_byte(value);
        return;
    }

    if (address >= base_address + 4 && address < end_address)
    {
        const u16 offset = (u16)(address - (base_address + 4));
        const auto update16 = [](u16& reg, const u16 off, const u8 byte)
        {
            if (off == 0) reg = (u16)((reg & 0xFF00) | byte);
            else if (off == 1) reg = (u16)((reg & 0x00FF) | (byte << 8));
        };
        if (offset >= 4 && offset < 6)
            update16(mode, (u16)(offset - 4), value);
        else if (offset >= 6 && offset < 8)
        {
            u16 next = control;
            update16(next, (u16)(offset - 6), value);
            write_control(next);
        }
        else if (offset >= 10 && offset < 12)
            update16(baud, (u16)(offset - 10), value);
    }
}

void Controller::write16(const u32 address, const u16 value)
{
    if (address == base_address)
    {
        handle_byte((u8)value);
        return;
    }
    if (address == base_address + 8)
    {
        mode = value;
        return;
    }
    if (address == base_address + 0xA)
    {
        write_control(value);
        return;
    }
    if (address == base_address + 0xE)
        baud = value;
}

void Controller::write32(const u32 address, const u32 value)
{
    if (address == base_address)
    {
        handle_byte((u8)value);
        return;
    }
    if (address == base_address + 8)
    {
        mode = (u16)value;
        return;
    }
    if (address == base_address + 0xA)
    {
        write_control((u16)value);
        return;
    }
    if (address == base_address + 0xE)
        baud = (u16)value;
}

bool Controller::step()
{
    if (irq_timer > 0 && --irq_timer == 0)
    {
        ack = false;
        if (!irq)
        {
            irq = true;
            return true;
        }
    }
    return false;
}

void Controller::handle_byte(const u8 value)
{
    rx_pending = true;

    if (device == 0)
    {
        if (value == 0x01) device = 1;
        else if (value == 0x81) device = 2;
    }

    if (device == 1)
    {
        if (pad_state == 0)
        {
            if (value == 0x01)
            {
                pad_state = 1;
                rx_data = 0xff;
            }
            else
                rx_data = 0xff;
        }
        else if (pad_state == 1)
        {
            if (value == 0x42)
            {
                pad_state = 2;
                rx_data = 0x41; // digital pad
            }
            else
            {
                pad_state = 0;
                rx_data = 0xff;
            }
        }
        else if (pad_state == 2)
        {
            pad_state = 3;
            rx_data = 0x5a;
        }
        else if (pad_state == 3)
        {
            pad_state = 4;
            rx_data = (u8)~buttons[0];
        }
        else
        {
            pad_state = 0;
            rx_data = (u8)~buttons[1];
        }

        ack = pad_state != 0;
        if (ack) irq_timer = 500;
        if (pad_state == 0) device = 0;
    }
    else if (device == 2)
    {
        // No memory card inserted; reply with idle bus.
        rx_data = 0xff;
        ack = false;
        device = 0;
    }
    else
    {
        rx_data = 0xff;
        ack = false;
    }
}

void Controller::write_control(const u16 value)
{
    control = value;
    if (value & (1 << 4))
        irq = false;
    if ((value & (1 << 1)) == 0)
    {
        device = 0;
        pad_state = 0;
    }
}
