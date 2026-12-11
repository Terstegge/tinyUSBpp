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
// Implementation of a generic FIFO with fixed size.
// The FIFO data type and size are the template parameters.
//
#ifndef TUPP_USB_FIFO_H
#define TUPP_USB_FIFO_H

template<typename T, int SIZE>
class fifo {
    static_assert(SIZE > 0, "FIFO size must be greater than 0");
public:
    fifo()
    : _need_wrap(_buffer + SIZE + 1),
      _get_ptr(_buffer),
      _put_ptr(_buffer) {}

    bool get(T & data) {
        if (_get_ptr == _put_ptr) {
            return false;
        }
        T * nextget = _get_ptr + 1;
        if (nextget == _need_wrap) {
            nextget = _buffer;
        }
        data = *_get_ptr;
        _get_ptr = nextget;
        return true;
    }

    bool put(const T & data) {
        T * nextput = _put_ptr + 1;
        if (nextput == _need_wrap) {
            nextput = _buffer;
        }
        if (nextput == _get_ptr) {
            return false;
        }
        *_put_ptr = data;
        _put_ptr  = nextput;
        return true;
    }

    int available_get() const {
        int res = _put_ptr - _get_ptr;
        if (res < 0) {
            res += (SIZE + 1);
        }
        return res;
    }

    int available_put() const {
        return SIZE - available_get();
    }

    void clear() {
        _get_ptr = _buffer;
        _put_ptr = _buffer;
    }

private:
    T           _buffer[SIZE + 1] {};
    T * const   _need_wrap;
    T * volatile _get_ptr;
    T * volatile _put_ptr;
};

#endif // TUPP_USB_FIFO_H
