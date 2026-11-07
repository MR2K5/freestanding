#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>

namespace DW_EH_PE {
using std::byte;

inline constexpr byte absptr{0};
inline constexpr byte pcrel{0x10};
inline constexpr byte textrel{0x20};
inline constexpr byte datarel{0x30};
inline constexpr byte funcrel{0x40};
inline constexpr byte aligned{0x50};

inline constexpr byte indirect{0x80};
inline constexpr byte omit{0xff};

inline constexpr byte uleb128{1};
inline constexpr byte udata2{2};
inline constexpr byte udata4{3};
inline constexpr byte udata8{4};

inline constexpr byte sleb128{0x9};
inline constexpr byte sdata2{0xA};
inline constexpr byte sdata4{0xB};
inline constexpr byte sdata8{0xC};

}  // namespace DW_EH_PE

// Read unsigned LEB128
inline uint64_t read_uleb128(std::byte const*& p) noexcept {
    uint64_t result = 0;
    int shift       = 0;
    while (true) {
        std::byte byte  = *p++;
        result         |= static_cast<uint64_t>(uint8_t(byte) & 0x7F) << shift;
        if (!(uint8_t(byte) & 0x80)) break;
        shift += 7;
    }
    return result;
}

// Read signed LEB128
inline int64_t read_sleb128(std::byte const*& p) noexcept {
    int64_t result = 0;
    int shift      = 0;
    uint8_t byte;
    do {
        byte    = uint8_t(*p++);
        result |= static_cast<int64_t>(byte & 0x7F) << shift;
        shift  += 7;
    } while (byte & 0x80);

    if ((shift < 64) && (byte & 0x40)) { result |= -(1ULL << shift); }
    return result;
}

inline std::optional<uintptr_t>
read_encoded_pointer(std::byte const*& p, std::byte encoding_, uintptr_t data_base = 0) noexcept {
    auto encoding = std::to_integer<uint8_t>(encoding_);
    if (encoding == 0xFF) return std::nullopt;  // DW_EH_PE_omit

    std::byte const* original_p = p;
    uintptr_t value             = 0;

    // 1. Decode Format (lower 4 bits)
    switch (encoding & 0x0F) {
    case 0x00:  // DW_EH_PE_absptr
        std::memcpy(&value, p, sizeof(uintptr_t));
        p += sizeof(uintptr_t);
        break;
    case 0x01:  // DW_EH_PE_uleb128
        value = read_uleb128(p);
        break;
    case 0x02: {  // DW_EH_PE_udata2
        uint16_t val;
        std::memcpy(&val, p, sizeof(val));
        value  = val;
        p     += 2;
        break;
    }
    case 0x03: {  // DW_EH_PE_udata4
        uint32_t val;
        std::memcpy(&val, p, sizeof(val));
        value  = val;
        p     += 4;
        break;
    }
    case 0x04: {  // DW_EH_PE_udata8
        uint64_t val;
        std::memcpy(&val, p, sizeof(val));
        value  = val;
        p     += 8;
        break;
    }
    case 0x09:  // DW_EH_PE_sleb128
        value = static_cast<uintptr_t>(read_sleb128(p));
        break;
    case 0x0A: {  // DW_EH_PE_sdata2
        int16_t val;
        std::memcpy(&val, p, sizeof(val));
        value  = (int64_t)val;
        p     += 2;
        break;
    }
    case 0x0B: {  // DW_EH_PE_sdata4
        int32_t val;
        std::memcpy(&val, p, sizeof(val));
        value  = (int64_t)val;
        p     += 4;
        break;
    }
    case 0x0C: {  // DW_EH_PE_sdata8
        int64_t val;
        std::memcpy(&val, p, sizeof(val));
        value  = val;
        p     += 8;
        break;
    }
    default: return std::nullopt;  // Unsupported format
    }

    if (value == 0) return value;

    // 2. Apply Base Offset (middle 4 bits)
    switch (encoding & 0x70) {
    case 0x00:  // Absolute
        break;
    case 0x10:  // DW_EH_PE_pcrel
        value += reinterpret_cast<uintptr_t>(original_p);
        break;
    case 0x20:  // DW_EH_PE_textrel
    case 0x30:  // DW_EH_PE_datarel
        value += data_base;
        break;
    default: break;
    }

    // 3. Indirect Dereference (high bit: 0x80)
    if (encoding & 0x80) {  // DW_EH_PE_indirect
        value = *reinterpret_cast<uintptr_t const*>(value);
    }

    return value;
}
