//    _   _             _    _  _____ ____
//   | | (_)           | |  | |/ ____|  _ \   _     _
//   | |_ _ _ __  _   _| |  | | (___ | |_) |_| |_ _| |_
//   | __| | '_ \| | | | |  | |\___ \|  _ < _   _|_   _|
//   | |_| | | | | |_| | |__| |____) | |_) | |_|   |_|
//    \__|_|_| |_|\__, |\____/|_____/|____/
//                __/ |
//               |___/
//
// This file is part of tinyUSB++, C++ based and easy to
// use library for USB host/device functionality.
// (c) A. Terstegge  (Andreas.Terstegge@gmail.com)
//
// Implementation of the USB endpoint class for
// the RP2350 using the pico-sdk
//
#ifndef TUPP_USB_ENDPOINT_RP2350_H
#define TUPP_USB_ENDPOINT_RP2350_H

class usb_interface;

#include "usb_endpoint.h"
#include "hardware/structs/usb.h"
#include "pico/critical_section.h"

extern "C" {
void isr_irq14(void);
};

class usb_endpoint_rp2350 : public usb_endpoint {
public:
    friend class usb_dcd;
    friend void isr_irq14(void);

    void enable_endpoint(bool b) override;

    void send_stall(bool b) override;
    bool is_stalled() const override;

    void send_NAK(bool b) override;

    void lock_endpoint()   override { critical_section_enter_blocking(&_cs); }
    void unlock_endpoint() override { critical_section_exit(&_cs); }

private:
    usb_endpoint_rp2350(uint8_t  addr,
                        TUPP::ep_attributes_t  type,
                        uint16_t packet_size = 64,
                        uint8_t  interval    = 0,
                        usb_interface * interface = nullptr);

    void _process_buffer();

    io_rw_32 *            _endp_ctrl;
    io_rw_32 *            _buff_ctrl;

    uint16_t              _hw_buffer_size;
    static uint8_t *      _next_free_buffer;

    uint32_t              _mask;

    void trigger_transfer(uint16_t len) override;

    static inline critical_section_t _cs;
    static inline bool _cs_initialized {false};
};

#endif  // TUPP_USB_ENDPOINT_RP2350_H
