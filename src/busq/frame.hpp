#pragma once

#include "busq/crc.hpp"
#include "busq/field.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace busq {

struct Frame {
    std::uint8_t version{1};
    std::uint8_t seq{0};
    std::uint8_t cmd{0};
    std::vector<std::uint8_t> payload;

    [[nodiscard]] bool operator==(const Frame&) const = default;
};

struct FramingConfig {
    std::vector<std::uint8_t> header{0xAA, 0x55};
    std::vector<std::uint8_t> footer;
    std::uint8_t version{1};
    bool include_version{true};
    bool include_seq{true};
    CrcKind crc{CrcKind::Crc16Modbus};
    Endian crc_endian{Endian::Little};
};

[[nodiscard]] std::vector<std::uint8_t> encodeFrame(const FramingConfig& config,
                                                    const Frame& frame);

/// Decode one frame. The header must be at offset 0.
///
/// When `consumed` is provided it receives the number of bytes the frame used,
/// which allows the caller to keep any trailing bytes for the next frame.
[[nodiscard]] Frame decodeFrame(const FramingConfig& config,
                                std::span<const std::uint8_t> data,
                                std::size_t* consumed = nullptr);

[[nodiscard]] std::optional<CrcKind> parseCrcKind(std::string_view text);
[[nodiscard]] std::string_view crcKindName(CrcKind kind);
[[nodiscard]] std::optional<Endian> parseEndian(std::string_view text);
[[nodiscard]] std::string_view endianName(Endian endian);

}  // namespace busq
