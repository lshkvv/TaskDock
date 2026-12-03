#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

// Закрывает HANDLE при выходе из области видимости.
// INVALID_HANDLE_VALUE хранится как пустой объект: для наших дескрипторов это тоже ошибка.
class Handle {
public:
    Handle() = default;
    explicit Handle(HANDLE handle) : handle_(normalize(handle)) {}
    ~Handle() { reset(); }

    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;

    Handle(Handle&& other) noexcept : handle_(other.handle_) { other.handle_ = nullptr; }
    Handle& operator=(Handle&& other) noexcept {
        if (this != &other) {
            reset();
            handle_ = other.handle_;
            other.handle_ = nullptr;
        }
        return *this;
    }

    HANDLE get() const { return handle_; }
    explicit operator bool() const { return handle_ != nullptr; }

    void reset(HANDLE handle = nullptr) {
        if (handle_ != nullptr) {
            CloseHandle(handle_);
        }
        handle_ = normalize(handle);
    }

    HANDLE release() {
        HANDLE current = handle_;
        handle_ = nullptr;
        return current;
    }

private:
    static HANDLE normalize(HANDLE handle) {
        return handle == INVALID_HANDLE_VALUE ? nullptr : handle;
    }

    HANDLE handle_ = nullptr;
};
