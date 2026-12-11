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
#ifndef TUPP_USB_DEVICE_CONTROLLER_H
#define TUPP_USB_DEVICE_CONTROLLER_H

class usb_device;
#include "usb_config.h"
#include "usb_dcd_interface.h"
#include "usb_endpoint.h"
#include <functional>

class usb_device_controller {
public:
    usb_device_controller(usb_dcd_interface & dcd, usb_device & device);

    // Create a new endpoint based on its address.
    usb_endpoint * create_endpoint(
            usb_interface & interface,
            const uint8_t         addr,
            const ep_attributes_t type,
            const uint16_t        packet_size = TUPP_DEFAULT_PAKET_SIZE,
            const uint8_t         interval    = TUPP_DEFAULT_POLL_INTERVAL) const {
        return _dcd.create_endpoint(addr, type, packet_size, interval, &interface);
    }

    // Create a new endpoint based on its address.
    usb_endpoint * create_endpoint(
            usb_interface & interface,
            const direction_t     direction,
            const ep_attributes_t type,
            const uint16_t        packet_size = TUPP_DEFAULT_PAKET_SIZE,
            const uint8_t         interval    = TUPP_DEFAULT_POLL_INTERVAL) const {
        return _dcd.create_endpoint(direction, type, packet_size, interval, &interface);
    }

    const volatile uint8_t & active_configuration;

    // Standard endpoints 0
    usb_endpoint * _ep0_in  {nullptr};
    usb_endpoint * _ep0_out {nullptr};

    std::function<void(uint8_t *, uint16_t)> handler;

    // Delegate synchronization methods to the HW driver
    void enter_critical() const { _dcd.enter_critical(); }
    void leave_critical() const { _dcd.leave_critical(); }

private:
    bool forward_request(setup_packet_t * pkt) const;

    void handle_set_address      (setup_packet_t * pkt) const;
    void handle_get_descriptor   (setup_packet_t * pkt);
    void handle_set_descriptor   (setup_packet_t * pkt) const;
    void handle_get_configuration(setup_packet_t * pkt);
    void handle_set_configuration(setup_packet_t * pkt);
    void handle_get_interface    (setup_packet_t * pkt) const;
    void handle_synch_frame      (setup_packet_t * pkt) const;
    void handle_set_interface    (setup_packet_t * pkt) const;
    void handle_get_status       (setup_packet_t * pkt) const;
    void handle_clear_feature    (setup_packet_t * pkt) const;
    void handle_set_feature      (setup_packet_t * pkt) const;

    usb_dcd_interface & _dcd;
    usb_device &        _device;
    volatile uint8_t    _active_configuration {0};
    // Buffer for device descriptors
    uint8_t             _buf[TUPP_MAX_DESC_SIZE] {};
};

#endif  // TUPP_USB_DEVICE_CONTROLLER_H

