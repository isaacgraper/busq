#include "busq/crc.hpp"

namespace busq {

std::size_t crcSize(CrcKind kind) {
    switch (kind) {
    case CrcKind::None:
        return 0;
    case CrcKind::Crc16Modbus:
    case CrcKind::Crc16Ccitt:
        return 2;
    case CrcKind::Xor8:
    case CrcKind::Sum8:
        return 1;
    }
    return 0;
}

std::uint16_t crc16Modbus(std::span<const std::uint8_t> data) {
    std::uint16_t crc = 0xFFFF;
    for (std::uint8_t byte : data) {
        crc ^= static_cast<std::uint16_t>(byte);
        for (int bit = 0; bit < 8; ++bit) {
            if ((crc & 0x0001U) != 0) {
                crc = static_cast<std::uint16_t>((crc >> 1U) ^ 0xA001U);
            } else {
                crc = static_cast<std::uint16_t>(crc >> 1U);
            }
        }
    }
    return crc;
}

std::uint16_t crc16Ccitt(std::span<const std::uint8_t> data) {
    std::uint16_t crc = 0xFFFF;
    for (std::uint8_t byte : data) {
        crc ^= static_cast<std::uint16_t>(static_cast<std::uint16_t>(byte) << 8U);
        for (int bit = 0; bit < 8; ++bit) {
            if ((crc & 0x8000U) != 0) {
                crc = static_cast<std::uint16_t>((crc << 1U) ^ 0x1021U);
            } else {
                crc = static_cast<std::uint16_t>(crc << 1U);
            }
        }
    }
    return crc;
}

std::uint8_t xor8(std::span<const std::uint8_t> data) {
    std::uint8_t value = 0;
    for (std::uint8_t byte : data) {
        value = static_cast<std::uint8_t>(value ^ byte);
    }
    return value;
}

std::uint8_t sum8(std::span<const std::uint8_t> data) {
    std::uint8_t value = 0;
    for (std::uint8_t byte : data) {
        value = static_cast<std::uint8_t>(value + byte);
    }
    return value;
}

}  // namespace busq
