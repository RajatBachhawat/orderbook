#pragma once
#include <bit>
#include <cstddef>
#include <cstdint>
#include <type_traits>

template <typename T>
std::enable_if_t<std::is_integral_v<T> && sizeof(T) == 2, T>
byteswap_impl(T value) {
    return static_cast<T>((static_cast<uint16_t>(value) << 8) | (static_cast<uint16_t>(value) >> 8));
}

template <typename T>
std::enable_if_t<std::is_integral_v<T> && sizeof(T) == 4, T>
byteswap_impl(T value) {
    uint32_t u_value = static_cast<uint32_t>(value);
    return static_cast<T>(
        ((u_value & 0x000000FF) << 24) |
        ((u_value & 0x0000FF00) << 8) |
        ((u_value & 0x00FF0000) >> 8) |
        ((u_value & 0xFF000000) >> 24)
    );
}

template <typename T>
std::enable_if_t<std::is_integral_v<T> && sizeof(T) == 8, T>
byteswap_impl(T value) {
    uint64_t u_value = static_cast<uint64_t>(value);
    return static_cast<T>(
        ((u_value & 0x00000000000000FFULL) << 56) |
        ((u_value & 0x000000000000FF00ULL) << 40) |
        ((u_value & 0x0000000000FF0000ULL) << 24) |
        ((u_value & 0x00000000FF000000ULL) << 8) |
        ((u_value & 0x000000FF00000000ULL) >> 8) |
        ((u_value & 0x0000FF0000000000ULL) >> 24) |
        ((u_value & 0x00FF000000000000ULL) >> 40) |
        ((u_value & 0xFF00000000000000ULL) >> 56)
    );
}

// Overload for 1-byte types (no swap needed)
template <typename T>
std::enable_if_t<std::is_integral_v<T> && sizeof(T) == 1, T>
byteswap_impl(T value) {
    return value;
}

// Public interface for byteswap
template <typename T>
T byteswap(T value) {
    return byteswap_impl(value);
}


namespace hft {
    static inline uintptr_t align_up(uintptr_t p, size_t a) noexcept {
        return (p + (a - 1)) & ~(a - 1);
    }
    template <std::endian MsgEndian, typename T>
    constexpr T msgtohost(T x) noexcept {
        if constexpr (std::endian::native == MsgEndian)
            return x;
        else
            return byteswap(x);
    }
}