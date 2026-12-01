#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace busq {

enum class CrcKind {
    None,
    Crc16Modbus,
    Crc16Ccitt,
    Xor8,
    Sum8,
};

[[nodiscard]] std::size_t crcSize(CrcKind kind);
[[nodiscard]] std::uint16_t crc16Modbus(std::span<const std::uint8_t> data);
[[nodiscard]] std::uint16_t crc16Ccitt(std::span<const std::uint8_t> data);
[[nodiscard]] std::uint8_t xor8(std::span<const std::uint8_t> data);
[[nodiscard]] std::uint8_t sum8(std::span<const std::uint8_t> data);

}  // namespace busq
