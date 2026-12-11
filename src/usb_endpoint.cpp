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
#include "usb_endpoint.h"
#include "usb_interface.h"
#include "usb_log.h"

using enum usb_log::log_level;

#if (TUPP_USE_BYTEWISE_MEMCPY)
    // Use a simple version of memcpy to prevent unaligned accesses.
    void tupp_memcpy (uint8_t *to, const uint8_t *from, size_t n) {
        while (n--) *to++ = *from++;
    }
#else
    // Use the standard memcpy
    #include <cstring>
    #define tupp_memcpy memcpy
#endif

usb_endpoint::usb_endpoint(
        usb_dcd_interface & dcd,
        const uint8_t addr,
        const ep_attributes_t transfer_type,
        const uint16_t packet_size,
        const uint8_t interval,
        usb_interface *interface)
: descriptor(_descriptor), _dcd(dcd) {
    // Set descriptor length
    _descriptor.bLength = sizeof(endpoint_descriptor_t);
    // Set descriptor type
    _descriptor.bDescriptorType = bDescriptorType_t::DESC_ENDPOINT;
    // Set up remaining descriptor items
    set_bEndpointAddress(addr);
    set_bmAttributes    (transfer_type);
    set_wMaxPacketSize  (packet_size);
    set_bInterval       (interval);
    // Add this endpoint to its parent interface, if existing
    if (interface) interface->add_endpoint(this);
}

void usb_endpoint::reset() {
    _dcd.enter_critical();
    abort_transfer();
    send_stall(false);
    send_NAK(false);
    _active = false;
    _need_zlp = false;
    _next_pid = 1;
    _dcd.leave_critical();
    TUPP_LOG(LOG_DEBUG, "reset()");
}

void usb_endpoint::start_transfer(uint8_t * buffer, const uint16_t len, const bool send_zlp) {
    _dcd.enter_critical();
    assert(!_active) ;
    // Mark this endpoint as active
    _active = true;
    // Store transfer parameters
    _data_ptr    = buffer;
    _data_len    = len;
    _current_ptr = buffer;
    _bytes_left  = len;
    _need_zlp    = send_zlp && is_IN() && (len > 0) &&
                   ((len % descriptor.wMaxPacketSize) == 0);
    // Trigger the transfer (in or out).
    // Limit size to max packet size.
    _current_len = len > descriptor.wMaxPacketSize ?
                   descriptor.wMaxPacketSize : len;

    if (is_IN() && _current_len) {
        // Copy the data from user buffer to the HW buffer
        tupp_memcpy(_hw_buffer, _current_ptr, _current_len);
        // Update transfer parameters
        _bytes_left  -= _current_len;
        _current_ptr += _current_len;
    }
    // Trigger the transfer in HW.
    trigger_transfer(_current_len);
    _dcd.leave_critical();
}

void usb_endpoint::handle_buffer_in(uint16_t) {
    _dcd.enter_critical();
    if (!_active) {
        _dcd.leave_critical();
        TUPP_LOG(LOG_WARNING, "handle_buffer_in: Endpoint not active!");
        return;
    }
    // Entering this method means that the hw controller
    // has sent a packet of data to the host.
    // Check if the last packet has been sent
    if (!_bytes_left) {
        // Send a terminating Zero-Length Packet if required
        if (_need_zlp) {
            _need_zlp = false;
            _current_len = 0;
            trigger_transfer(0);
            _dcd.leave_critical();
            return;
        }
        // Call user handler which will report the
        // complete data which was sent to the host.
        _active = false;
        _dcd.leave_critical();
        if (data_handler) {
            data_handler(_data_ptr, _data_len);
        }
        return;
    }
    // We need to send more data to the host. So prepare
    // a consecutive transfer. Limit the transfer size to
    // the maximum packet size.
    _current_len = _bytes_left > descriptor.wMaxPacketSize ?
                   descriptor.wMaxPacketSize : _bytes_left;
    // Copy the data from user buffer to the HW buffer
    tupp_memcpy(_hw_buffer, _current_ptr, _current_len);
    // Update transfer parameters
    _bytes_left  -= _current_len;
    _current_ptr += _current_len;
    // Finally trigger the transfer
    trigger_transfer(_current_len);
    _dcd.leave_critical();
}

void usb_endpoint::handle_buffer_out(const uint16_t len) {
    _dcd.enter_critical();
    if (!_active) {
        _dcd.leave_critical();
        TUPP_LOG(LOG_WARNING, "handle_buffer_out: Endpoint not active!");
        return;
    }
    // Entering this method means that the host has sent us a
    // new data packet. Copy all received bytes to the user buffer.
    tupp_memcpy(_current_ptr, _hw_buffer, len);
    // Update transfer parameters
    _bytes_left  -= len;
    _current_ptr += len;
    // We terminate the transfer if we either have received
    // all bytes or received a 'short' packet, which returned
    // fewer bytes than expected.
    if ((_bytes_left == 0) || (len < _current_len)) {
        // Let the user handler consume the complete
        // received data set.
        _active = false;
        _dcd.leave_critical();
        if (data_handler) {
            data_handler(_data_ptr, _data_len - _bytes_left);
        }
        return;
    }
    // More bytes to receive, so trigger a new transfer.
    // Limit the transfer size to the maximum packet size.
    _current_len = _bytes_left > descriptor.wMaxPacketSize ?
                   descriptor.wMaxPacketSize : _bytes_left;
    // Finally trigger the transfer
    trigger_transfer(_current_len);
    _dcd.leave_critical();
}
