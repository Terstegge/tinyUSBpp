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
#include <cassert>
#include <cstdlib>
#include <cstring>

#include "usb_cdc_acm_device.h"
#include "usb_structs.h"
#include "usb_log.h"

using namespace TUPP;
using enum bInterfaceClass_t;
using enum bInterfaceSubClass_t;
using enum bInterfaceProtocol_t;
using enum ep_attributes_t;
using enum direction_t;
using enum usb_log::log_level;

usb_cdc_acm_device::usb_cdc_acm_device(
        usb_device_controller & controller,
        usb_configuration & configuration)
: line_coding(_line_coding),
  interface_association(_assoc),
  interface_control(_if_ctrl),
  interface_data(_if_data),
 _controller(controller),
 _configuration(configuration)
{
    TUPP_LOG(LOG_DEBUG, "usb_cdc_acm_device() @%x", this);

    // USB interface association descriptor config
    //////////////////////////////////////////////
    _assoc.set_bFunctionClass   (IF_CLASS_CDC);
    _assoc.set_bFunctionSubClass(IF_SUBCLASS_ABSTRACT_CONTROL_MODEL);
    _assoc.set_bFunctionProtocol(IF_PROTOCOL_NONE);

    // USB interface descriptors config
    ///////////////////////////////////
    _if_ctrl.set_bInterfaceClass   (IF_CLASS_CDC);
    _if_ctrl.set_bInterfaceSubClass(IF_SUBCLASS_ABSTRACT_CONTROL_MODEL);
    _if_ctrl.set_bInterfaceProtocol(IF_PROTOCOL_NONE);
    _if_ctrl.set_InterfaceName     ("CDC-ACM UART Interface");

    _if_data.set_bInterfaceClass   (IF_CLASS_CDC_DATA);
    _if_data.set_bInterfaceProtocol(IF_PROTOCOL_NONE);

    // USB Functional Descriptors config
    ////////////////////////////////////
    _header_fd.set_bcdCDC(0x0120);

    _call_mgmt_fd.set_bmCapabilities({
        .handle_call_management         = 0,
        .call_management_via_data_class = 0
    });
    _call_mgmt_fd.set_bDataInterface(_if_data.descriptor.bInterfaceNumber);

    _acm_fd.set_bmCapabilities({
        .comm_feature_support           = 0,
        .line_coding_support            = 1,
        .send_break_support             = 1,
        .network_connection_support     = 0
    });

    _union_fd.set_bControlInterface     (_if_ctrl.descriptor.bInterfaceNumber);
    _union_fd.set_bSubordinateInterface0(_if_data.descriptor.bInterfaceNumber);

    // USB endpoints
    ////////////////
    _ep_data_in  = controller.create_endpoint(_if_data, DIR_IN,  TRANS_BULK);
    _ep_data_out = controller.create_endpoint(_if_data, DIR_OUT, TRANS_BULK);
    _ep_ctrl_in  = controller.create_endpoint(_if_ctrl, DIR_IN,  TRANS_INTERRUPT);

    // Prepare new request to receive data
    //////////////////////////////////////
    _ep_data_out->start_transfer(_buffer_out, _ep_data_out->descriptor.wMaxPacketSize);

    // Endpoint handlers
    ////////////////////
    _ep_data_out->data_handler = [&](const uint8_t *buf, uint16_t len) {
        _controller.enter_critical();
        // Copy all available bytes to the fifo
        for (int i = 0; i < len; ++i) {
            bool b = _received_data.put(buf[i]);
            assert(b);
        }
        // Check if we need to stop incoming data
        bool stop_rx = (_received_data.available_put() < (2 * _ep_data_out->descriptor.wMaxPacketSize));
        _controller.leave_critical();

        if (stop_rx) {
            _ep_data_out->send_NAK(true);
        }

        // Call user handler if existing (outside critical section!)
        if (received_handler) {
            received_handler();
        }

        // Trigger a new reception
        _ep_data_out->start_transfer(_buffer_out, _ep_data_out->descriptor.wMaxPacketSize);
    };

    _ep_data_in->data_handler = [&](uint8_t *, uint16_t) {
        _try_start_tx();
        if (transmitted_handler) {
            transmitted_handler();
        }
    };

    // Handler for CDC ACM specific requests
    ////////////////////////////////////////
    _if_ctrl.setup_handler = [&](TUPP::setup_packet_t *pkt) {
        switch(pkt->bRequest) {
            case bRequest_t::REQ_CDC_SET_LINE_CODING: {
                TUPP_LOG(LOG_INFO, "Handling REQ_CDC_SET_LINE_CODING");
                assert(pkt->wLength == sizeof(_line_coding) );
                // Set the data handler
                controller.handler = [&] (const uint8_t * data, uint16_t len) {
                    (void)data;
                    (void)len;
                    assert(data == (uint8_t *)&line_coding);
                    assert(len  == sizeof(CDC::line_coding_t));
                    if (line_coding_handler) {
                        line_coding_handler(line_coding);
                    }
                };
                // Receive line coding info
                controller._ep0_out->start_transfer((uint8_t *)&_line_coding,
                                                    sizeof(_line_coding));
                break;
            }
            case bRequest_t::REQ_CDC_GET_LINE_CODING: {
                TUPP_LOG(LOG_INFO, "Handling REQ_CDC_GET_LINE_CODING");
                assert(pkt->wLength == sizeof(_line_coding) );
                controller._ep0_in->start_transfer((uint8_t *)&_line_coding,
                                                   sizeof(_line_coding));
                break;
            }
            case bRequest_t::REQ_CDC_SET_CONTROL_LINE_STATE: {
                TUPP_LOG(LOG_INFO, "Handling REQ_CDC_SET_CONTROL_LINE_STATE");
                // Call user handler (should be short)
                if (control_line_handler) {
                    control_line_handler(pkt->wValue & 0x0001,
                                         pkt->wValue & 0x0002);
                }
                // Status stage
                controller._ep0_in->send_zlp_data1();
                break;
            }
            case bRequest_t::REQ_CDC_SEND_BREAK: {
                TUPP_LOG(LOG_INFO, "Handling REQ_CDC_SEND_BREAK");
                // Call user handler (should be short)
                if (break_handler) {
                    break_handler(pkt->wValue);
                }
                // Status stage
                controller._ep0_in->send_zlp_data1();
                break;
            }
            default: {
                TUPP_LOG(LOG_ERROR, "Unsupported CDC command 0x%x", pkt->bRequest);
                controller._ep0_in->send_stall(true);
                controller._ep0_out->send_stall(true);
            }
        }
    };
}

void usb_cdc_acm_device::_try_start_tx() {
    _controller.enter_critical();
    if (!_ep_data_in->is_active()) {
        uint16_t len = 0;
        for (; len < _ep_data_in->descriptor.wMaxPacketSize; ++len) {
            if (!_data_to_transmit.get(_buffer_in[len])) {
                break;
            }
        }
        if (len > 0) {
            _ep_data_in->start_transfer(_buffer_in, len);
        }
    }
    _controller.leave_critical();
}

uint16_t usb_cdc_acm_device::read(uint8_t *buf, uint16_t max_len) {
    uint8_t  val = 0;
    uint16_t len = 0;
    _controller.enter_critical();
    for (; len < max_len; ++len) {
        if (_received_data.get(val)) {
            buf[len] = val;
        } else {
            break;
        }
    }
    bool can_receive = (_received_data.available_put() >=
                       (2 * _ep_data_out->descriptor.wMaxPacketSize));
    _controller.leave_critical();

    if (can_receive) {
        _ep_data_out->send_NAK(false);
    }
    return len;
}

uint32_t usb_cdc_acm_device::write(const uint8_t *buf, uint32_t len) {
    uint32_t written = 0;
    _controller.enter_critical();
    for (uint32_t i = 0; i < len; ++i) {
        if (_data_to_transmit.put(buf[i])) {
            written++;
        } else {
            break;
        }
    }
    _controller.leave_critical();

    _try_start_tx();
    return written;
}

bool usb_cdc_acm_device::notify_serial_state(const TUPP::CDC::bmUartState_t & state) {
    TUPP_LOG(LOG_DEBUG, "notify_serial_state()");
    _controller.enter_critical();
    if (_ep_ctrl_in->is_active()) {
        _controller.leave_critical();
        return false;
    }
    _serial_state.wIndex = _if_ctrl.descriptor.bInterfaceNumber;
    _serial_state.bmUartState = state;
    // Send notification to host
    _ep_ctrl_in->start_transfer((uint8_t *)&_serial_state, sizeof(_serial_state));
    _controller.leave_critical();
    return true;
}

char * usb_cdc_acm_device::line_coding_2_str() {
    TUPP_LOG(LOG_DEBUG, "line_coding_2_str()");
    const char *parity[5] = {"N", "O", "E", "M", "S"};
    const char *stop[3] = {"1", "1.5", "2"};
    char * cp = _line_coding_str;
    itoa((int)line_coding.dwDTERate, cp, 10);
    strcat(_line_coding_str, " baud ");
    cp += strlen(_line_coding_str);
    itoa(line_coding.bDataBits, cp, 10);
    strcat(_line_coding_str, parity[(int) line_coding.bParityType]);
    strcat(_line_coding_str, stop  [(int) line_coding.bCharFormat]);
    return _line_coding_str;
}
