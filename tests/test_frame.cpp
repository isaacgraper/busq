#include "busq/error.hpp"
#include "busq/frame.hpp"

#include <doctest/doctest.h>

#include <cstdint>
#include <span>
#include <vector>

namespace {

busq::Frame sampleFrame() {
    busq::Frame frame;
    frame.version = 1;
    frame.seq = 7;
    frame.cmd = 0x01;
    frame.payload = {0x01};
    return frame;
}

}  // namespace

TEST_CASE("a frame round-trips through encode and decode") {
    const busq::FramingConfig config;
    const busq::Frame frame = sampleFrame();

    const std::vector<std::uint8_t> bytes = busq::encodeFrame(config, frame);

    REQUIRE(bytes.size() == 9);
    CHECK(bytes[0] == 0xAA);
    CHECK(bytes[1] == 0x55);
    CHECK(bytes[2] == 0x01);  // version
    CHECK(bytes[3] == 0x07);  // sequence
    CHECK(bytes[4] == 0x01);  // command
    CHECK(bytes[5] == 0x01);  // payload length
    CHECK(bytes[6] == 0x01);  // payload

    std::size_t consumed = 0;
    const busq::Frame decoded = busq::decodeFrame(config, bytes, &consumed);
    CHECK(decoded == frame);
    CHECK(consumed == bytes.size());
}

TEST_CASE("a corrupted payload fails the CRC check") {
    const busq::FramingConfig config;
    std::vector<std::uint8_t> bytes = busq::encodeFrame(config, sampleFrame());
    bytes[6] ^= 0x01;

    CHECK_THROWS_AS(busq::decodeFrame(config, bytes), busq::BusqError);
}

TEST_CASE("a truncated frame is rejected") {
    const busq::FramingConfig config;
    const std::vector<std::uint8_t> bytes = busq::encodeFrame(config, sampleFrame());
    const std::span<const std::uint8_t> shortened(bytes.data(), bytes.size() - 1);

    CHECK_THROWS_AS(busq::decodeFrame(config, shortened), busq::BusqError);
}

TEST_CASE("a wrong header is rejected") {
    const busq::FramingConfig config;
    std::vector<std::uint8_t> bytes = busq::encodeFrame(config, sampleFrame());
    bytes[0] = 0x00;

    CHECK_THROWS_AS(busq::decodeFrame(config, bytes), busq::BusqError);
}

TEST_CASE("decoding reports how many bytes the frame used") {
    const busq::FramingConfig config;
    std::vector<std::uint8_t> bytes = busq::encodeFrame(config, sampleFrame());
    const std::size_t frame_size = bytes.size();
    bytes.push_back(0xAA);
    bytes.push_back(0x55);

    std::size_t consumed = 0;
    busq::decodeFrame(config, bytes, &consumed);
    CHECK(consumed == frame_size);
}

TEST_CASE("version and sequence are optional") {
    busq::FramingConfig config;
    config.include_version = false;
    config.include_seq = false;
    config.crc = busq::CrcKind::Xor8;

    const busq::Frame frame = sampleFrame();
    const std::vector<std::uint8_t> bytes = busq::encodeFrame(config, frame);

    CHECK(bytes[2] == frame.cmd);

    const busq::Frame decoded = busq::decodeFrame(config, bytes);
    CHECK(decoded.cmd == frame.cmd);
    CHECK(decoded.payload == frame.payload);
}

TEST_CASE("a footer is validated and consumed") {
    busq::FramingConfig config;
    config.footer = {0x0D, 0x0A};

    const std::vector<std::uint8_t> bytes = busq::encodeFrame(config, sampleFrame());
    REQUIRE(bytes.size() >= 2);
    CHECK(bytes[bytes.size() - 2] == 0x0D);
    CHECK(bytes[bytes.size() - 1] == 0x0A);

    std::size_t consumed = 0;
    busq::decodeFrame(config, bytes, &consumed);
    CHECK(consumed == bytes.size());
}

TEST_CASE("a payload larger than one length byte is refused") {
    const busq::FramingConfig config;
    busq::Frame frame = sampleFrame();
    frame.payload.assign(256, 0x00);

    CHECK_THROWS_AS(busq::encodeFrame(config, frame), busq::BusqError);
}
