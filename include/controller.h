#pragma once

class Controller
{
public:
    static constexpr u32 base_address = 0x1F801040;
    static constexpr u32 end_address = 0x1F801050;

    u8 read8(const u32 address);
    u16 read16(const u32 address);
    u32 read32(const u32 address);
    void write8(const u32 address, const u8 value);
    void write16(const u32 address, const u16 value);
    void write32(const u32 address, const u32 value);

    // Returns true when the controller interrupt should be raised.
    bool step();

private:
    u8 rx_data = 0xff;
    bool rx_pending = false;
    bool ack = false;
    bool irq = false;
    u32 irq_timer = 0;
    u16 mode = 0;
    u16 control = 0;
    u16 baud = 0;
    u8 device = 0; // 0 = none, 1 = controller, 2 = memory card
    u8 pad_state = 0;
    u8 buttons[2] = {}; // pressed bits (returned inverted)

    void handle_byte(const u8 value);
    void write_control(const u16 value);
};
