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
#include "usb_dcd.h"
#include "usb_endpoint_rp2040.h"
#include "usb_log.h"
#include "hardware/structs/usb.h"
#include <cassert>

#define usb_hw_set   ((usb_hw_t *)hw_set_alias_untyped(usb_hw))
#define usb_hw_clear ((usb_hw_t *)hw_clear_alias_untyped(usb_hw))

uint8_t * usb_endpoint_rp2040::_next_free_buffer = (uint8_t *)USBCTRL_DPRAM_BASE + 0x180;

usb_endpoint_rp2040::usb_endpoint_rp2040(usb_dcd & dcd,
                                         const uint8_t  addr,
                                         ep_attributes_t transfer_type,
                                         uint16_t packet_size,
                                         const uint8_t  interval,
                                         usb_interface * interface)
: usb_endpoint(dcd, addr, transfer_type, packet_size, interval, interface),
  _dcd(dcd)
{
    // Align packet size to multiples of 64 byte
    if (packet_size & 0x3f) packet_size += 64;
    packet_size &= 0xffc0;
    set_wMaxPacketSize(packet_size);

    // Set Hardware registers
    const uint8_t ep_num = addr & 0x0f;
    const uint8_t offset = ep_num << 1;

    if (ep_num) {
        _endp_ctrl = is_IN() ? &usb_dpram->ep_ctrl[ep_num - 1].in
                             : &usb_dpram->ep_ctrl[ep_num - 1].out;
        // Set buffer address in DPRAM
        _hw_buffer = _next_free_buffer;
        _next_free_buffer += packet_size;
        _hw_buffer_size = packet_size;
        assert(_next_free_buffer <= (uint8_t *)USBCTRL_DPRAM_BASE + 0x1000);
    } else {
        // Handle special case EP0
        _endp_ctrl = nullptr;
        _hw_buffer = (uint8_t *)USBCTRL_DPRAM_BASE + 0x100;
        _hw_buffer_size = packet_size;
        assert(_hw_buffer_size == 64);
    }
    _buff_ctrl = is_IN() ? &usb_dpram->ep_buf_ctrl[ep_num].in
                         : &usb_dpram->ep_buf_ctrl[ep_num].out;

    // Set endpoint control register
    if (_endp_ctrl) {
        *_endp_ctrl = EP_CTRL_ENABLE_BITS
                    | EP_CTRL_INTERRUPT_PER_BUFFER
                    | ((uint32_t)descriptor.bmAttributes << EP_CTRL_BUFFER_TYPE_LSB)
                    | ((uint32_t)_hw_buffer & 0xffff);
        *_endp_ctrl &= ~EP_CTRL_ENABLE_BITS;
    }

    // Initial PID value
    _next_pid = 0;

    // Initialize bitmask (used for some registers)
    _mask = 1u << offset;
    if (!is_IN()) _mask <<= 1;

    // Store this endpoint in lookup table
    _dcd._endpoints[ep_num][addr >> 7] = this;
}

void usb_endpoint_rp2040::_process_buffer() {
    // Dispatch request according endpoint direction
    if (is_IN()) {
        _dcd.check_address();
        handle_buffer_in((*_buff_ctrl) & USB_BUF_CTRL_LEN_MASK);
    } else {
        handle_buffer_out((*_buff_ctrl) & USB_BUF_CTRL_LEN_MASK);
    }
}

void usb_endpoint_rp2040::enable_endpoint(bool b) {
    TUPP_LOG(LOG_INFO, "Endpoint 0x%x enabled: %b", descriptor.bEndpointAddress, b);
    if (_endp_ctrl) {
        if (b) {
            *_endp_ctrl |= EP_CTRL_ENABLE_BITS;
        } else {
            *_endp_ctrl &= ~EP_CTRL_ENABLE_BITS;
        }
    }
}

void usb_endpoint_rp2040::abort_transfer() {
    if ((*_buff_ctrl) & USB_BUF_CTRL_AVAIL) {
        usb_hw_set->abort = _mask;
        while ((usb_hw->abort_done & _mask) == 0) { }
        *_buff_ctrl = 0;
        usb_hw_clear->abort_done = _mask;
        usb_hw_clear->abort      = _mask;
    }
}

void usb_endpoint_rp2040::send_NAK(bool b) {
    if (b) {
        usb_hw_set->abort = _mask;
    } else {
        usb_hw_clear->abort = _mask;
    }
}

void usb_endpoint_rp2040::send_stall(bool b) {
    if (b) {
        if ((descriptor.bEndpointAddress & 0xf) == 0) {
            usb_hw_set->ep_stall_arm = _mask;
        }
        *_buff_ctrl |= USB_BUF_CTRL_STALL;
        _next_pid = 0;
    } else {
        _next_pid = 0;
        *_buff_ctrl &= ~(USB_BUF_CTRL_STALL | USB_BUF_CTRL_AVAIL);
    }
}

bool usb_endpoint_rp2040::is_stalled() const {
    return ((*_buff_ctrl) & USB_BUF_CTRL_STALL) != 0;
}

void usb_endpoint_rp2040::trigger_transfer(uint16_t len) {
    assert(((*_buff_ctrl) & USB_BUF_CTRL_AVAIL) == 0);

    // 1. Prepare buffer control value without USB_BUF_CTRL_AVAIL
    uint32_t ctrl = len & USB_BUF_CTRL_LEN_MASK;
    if (_next_pid) ctrl |= USB_BUF_CTRL_DATA1_PID;
    if (is_IN())   ctrl |= USB_BUF_CTRL_FULL;
    // Flip PID for next transfer
    _next_pid ^= 1;

    // 2. Write configuration bits to DPRAM first
    *_buff_ctrl = ctrl;

    // 3. Synchronize clk_sys -> clk_usb (48 MHz) clock domain crossing
    //    (RP2040 Datasheet 4.1.2.5.1): Wait at least 3 USB clock cycles
    //    (~62.5 ns) before setting AVAILABLE_0 so the SIE samples stable
    //    LENGTH/PID/FULL bits. At 200 MHz sys_clk (5 ns/cycle),
    //    16 NOPs = 80 ns (~3.8 USB cycles).
    __asm volatile (
        "nop \n nop \n nop \n nop \n"
        "nop \n nop \n nop \n nop \n"
        "nop \n nop \n nop \n nop \n"
        "nop \n nop \n nop \n nop \n"
        ::: "memory"
    );

    // 4. Now set USB_BUF_CTRL_AVAIL
    ctrl |= USB_BUF_CTRL_AVAIL;
    *_buff_ctrl = ctrl;
}
