#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace busq {

[[nodiscard]] std::string toHex(std::span<const std::uint8_t> bytes);
[[nodiscard]] std::string toSpacedHex(std::span<const std::uint8_t> bytes);
[[nodiscard]] std::string toHexByte(std::uint8_t byte);

/// Parse a byte sequence written as hex pairs, spaced bytes, or comma lists.
///
/// Accepted forms: "AA55", "AA 55", "0xAA,0x55", "[0xAA, 0x55]", "0x01,2,3".
[[nodiscard]] std::vector<std::uint8_t> parseBytes(std::string_view text);

}  // namespace busq
