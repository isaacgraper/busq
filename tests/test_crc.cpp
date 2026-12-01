#include "busq/crc.hpp"

#include <doctest/doctest.h>

#include <array>
#include <cstdint>

namespace {

const std::array<std::uint8_t, 9> kCheck = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};

}  // namespace

TEST_CASE("crc16 modbus matches the standard check value") {
    CHECK(busq::crc16Modbus(kCheck) == 0x4B37);
}

TEST_CASE("crc16 ccitt matches the standard check value") {
    CHECK(busq::crc16Ccitt(kCheck) == 0x29B1);
}

TEST_CASE("crc16 detects a single flipped bit") {
    std::array<std::uint8_t, 9> corrupted = kCheck;
    corrupted[4] ^= 0x01;
    CHECK(busq::crc16Modbus(corrupted) != busq::crc16Modbus(kCheck));
}

TEST_CASE("simple checksums") {
    const std::array<std::uint8_t, 3> data = {0x01, 0x02, 0x03};
    CHECK(busq::xor8(data) == 0x00);
    CHECK(busq::sum8(data) == 0x06);
}

TEST_CASE("crc size follows the kind") {
    CHECK(busq::crcSize(busq::CrcKind::None) == 0);
    CHECK(busq::crcSize(busq::CrcKind::Xor8) == 1);
    CHECK(busq::crcSize(busq::CrcKind::Sum8) == 1);
    CHECK(busq::crcSize(busq::CrcKind::Crc16Modbus) == 2);
    CHECK(busq::crcSize(busq::CrcKind::Crc16Ccitt) == 2);
}
