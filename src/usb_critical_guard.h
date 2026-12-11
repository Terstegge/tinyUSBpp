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
#ifndef TUPP_USB_CRITICAL_GUARD_H
#define TUPP_USB_CRITICAL_GUARD_H

namespace TUPP {

    template <typename T>
    class usb_critical_guard {
    public:
        explicit usb_critical_guard(T & obj) : _obj(obj) {
            _obj.enter_critical();
        }

        ~usb_critical_guard() {
            _obj.leave_critical();
        }

        // No copy, no move, no assignment
        usb_critical_guard             (const usb_critical_guard &) = delete;
        usb_critical_guard & operator= (const usb_critical_guard &) = delete;
        usb_critical_guard             (usb_critical_guard &&)      = delete;
        usb_critical_guard & operator= (usb_critical_guard &&)      = delete;

    private:
        T & _obj;
    };

} // namespace TUPP

#endif // TUPP_USB_CRITICAL_GUARD_H
