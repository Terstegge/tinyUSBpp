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
// This class is the virtual base class for a concrete
// endpoint implementation. The virtual methods will have
// to be implemented by the hardware-specific class.
//
#ifndef TUPP_USB_ENDPOINT_H
#define TUPP_USB_ENDPOINT_H

#include <cassert>
#include <cstdint>
#include <functional>

#include "usb_dcd_interface.h"
#include "usb_structs.h"
#include "usb_config.h"
using namespace TUPP;

class usb_interface;

class usb_endpoint {
public:
    // No copy, no assignment
    usb_endpoint(const usb_endpoint &) = delete;
    usb_endpoint & operator= (const usb_endpoint &) = delete;

    // Methods to set the descriptor elements
    void set_bEndpointAddress(uint8_t n) {
        _descriptor.bEndpointAddress = n;
    }
    void set_bmAttributes(ep_attributes_t n) {
        _descriptor.bmAttributes = n;
    }
    void set_wMaxPacketSize(uint16_t n) {
        _descriptor.wMaxPacketSize = n;
    }
    void set_bInterval(uint8_t n) {
        _descriptor.bInterval = n;
    }

    // Return true if this endpoint is an IN-endpoint
    bool is_IN() const {
        return descriptor.bEndpointAddress & 0x80;
    }
    // Return true if this endpoint is in a transaction
    bool is_active() const {
        return _active;
    }
    // Send ZLP (Zero-Length Packet) with DATA1 pid
    inline void send_zlp_data1() {
        assert (_next_pid == 1);
        start_transfer(nullptr, 0);
    }

    // Read-only version of our descriptor
    const endpoint_descriptor_t & descriptor;

    // The data handler which is called when a transaction
    // to/from the host has finished.
    std::function<void(uint8_t * buffer, uint16_t len)> data_handler;

    // The setup message handler which handles all
    // commands directed to this endpoint. Will be
    // called by the usb_device_controller.
    std::function<void(TUPP::setup_packet_t * packet)> setup_handler;

    // Reset this endpoint to its default state
    // (no stall, no NAK, not active, next PID = 1)
    void reset();

    // Start a transfer on this endpoint (data stage).
    // If send_zlp is true on an IN endpoint and len is a non-zero
    // multiple of wMaxPacketSize, a terminating Zero-Length Packet
    // will be sent automatically after the last data packet.
    void start_transfer(uint8_t * buffer, uint16_t len, bool send_zlp = false);

    // (De-)Activate this endpoint
    virtual void enable_endpoint(bool b) = 0;

    // In usb_endpoint.h (public oder protected):
    virtual void abort_transfer() = 0;

    // If parameter is true, reply with NAK from
    // next packet on, until this method is called
    // again with 'false'.
    virtual void send_NAK(bool b) = 0;

    // Stall/Un-Stall this endpoint
    virtual void send_stall(bool b) = 0;

    // Get the STALLed status
    virtual bool is_stalled() const = 0;

protected:
    // The endpoint CTOR is only accessible from the
    // derived implementations of this class
    usb_endpoint(
            usb_dcd_interface & dcd,
            uint8_t addr,
            ep_attributes_t  transfer_type,
            uint16_t packet_size = TUPP_DEFAULT_PAKET_SIZE,
            uint8_t  interval    = TUPP_DEFAULT_POLL_INTERVAL,
            usb_interface * interface = nullptr);

    void handle_buffer_in (uint16_t len);
    void handle_buffer_out(uint16_t len);

    virtual void trigger_transfer(uint16_t len) = 0;

    usb_dcd_interface & _dcd;

    // PID used for next transfer
    uint8_t         _next_pid {0};
    uint8_t *       _data_ptr {};
    uint16_t        _data_len {};
    uint8_t *       _current_ptr {};
    uint16_t        _current_len {};
    uint16_t        _bytes_left {};
    bool            _need_zlp {false};

    volatile bool   _active {false};

    uint8_t *       _hw_buffer {};

    virtual ~usb_endpoint() = default;

private:
    // The endpoint descriptor
    TUPP::endpoint_descriptor_t _descriptor {};
};

#endif // TUPP_USB_ENDPOINT_H

