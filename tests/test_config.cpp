#include "busq/config.hpp"
#include "busq/error.hpp"

#include <doctest/doctest.h>

#include <chrono>
#include <string>

namespace {

const std::string kProfile = R"(
version: 1
name: bench
transport:
  type: fake
  timeout: 250ms
  retries: 2
  framing:
    header: [0xAA, 0x55]
    crc: crc16-modbus
  fake:
    responses:
      ping:
        fields:
          ok: 1
commands:
  ping:
    description: ping the board
    request:
      cmd: 0x01
      fields:
        - { name: target, type: u8, default: 1 }
    response:
      cmd: 0x81
      fields:
        - { name: ok, type: u8 }
  empty:
    request: { cmd: 0x02 }
    response: {}
)";

busq::Config load(const std::string& text = kProfile) {
    return busq::ConfigLoader::fromString(text, "test-profile");
}

}  // namespace

TEST_CASE("a profile loads commands and transport settings") {
    const busq::Config config = load();

    CHECK(config.schema_version == 1);
    CHECK(config.name == "bench");
    CHECK(config.transport.type == "fake");
    CHECK(config.transport.timeout == std::chrono::milliseconds(250));
    CHECK(config.transport.retries == 2);
    CHECK(config.transport.framing.header.size() == 2);
    CHECK(config.transport.framing.header[0] == 0xAA);
    CHECK(config.transport.framing.header[1] == 0x55);
    CHECK(config.transport.framing.crc == busq::CrcKind::Crc16Modbus);

    REQUIRE(config.commands.size() == 2);
    const busq::CommandSpec& ping = config.commands.at("ping");
    CHECK(ping.request_cmd == 0x01);
    CHECK(ping.response_cmd == 0x81);
    CHECK(ping.request_fields.size() == 1);
    CHECK(ping.request_fields[0].name == "target");
    CHECK(ping.request_fields[0].default_value.has_value());

    CHECK(config.transport.fake_responses.count("ping") == 1);
}

TEST_CASE("a response command defaults to request or 0x80") {
    const busq::Config config = load();
    const busq::CommandSpec& empty = config.commands.at("empty");
    CHECK(empty.response_cmd == 0x82);
    CHECK(empty.request_fields.empty());
    CHECK(empty.response_fields.empty());
}

TEST_CASE("a missing commands block is rejected") {
    CHECK_THROWS_AS(load("transport:\n  type: fake\n"), busq::BusqError);
}

TEST_CASE("an unknown transport is rejected") {
    CHECK_THROWS_AS(load(R"(
transport:
  type: carrier-pigeon
commands:
  ping:
    request: { cmd: 1 }
    response: { cmd: 2 }
)"),
                    busq::BusqError);
}

TEST_CASE("an unknown field type is rejected") {
    CHECK_THROWS_AS(load(R"(
transport:
  type: fake
commands:
  ping:
    request:
      cmd: 1
      fields:
        - { name: value, type: quadruple }
    response: { cmd: 2 }
)"),
                    busq::BusqError);
}

TEST_CASE("duplicate field names are rejected") {
    CHECK_THROWS_AS(load(R"(
transport:
  type: fake
commands:
  ping:
    request:
      cmd: 1
      fields:
        - { name: value, type: u8 }
        - { name: value, type: u8 }
    response: { cmd: 2 }
)"),
                    busq::BusqError);
}

TEST_CASE("bytes need a length or rest") {
    CHECK_THROWS_AS(load(R"(
transport:
  type: fake
commands:
  ping:
    request:
      cmd: 1
      fields:
        - { name: data, type: bytes }
    response: { cmd: 2 }
)"),
                    busq::BusqError);
}

TEST_CASE("an invalid duration is rejected") {
    CHECK_THROWS_AS(load(R"(
transport:
  type: fake
  timeout: soon
commands:
  ping:
    request: { cmd: 1 }
    response: { cmd: 2 }
)"),
                    busq::BusqError);
}

TEST_CASE("environment references expand with a fallback") {
    const busq::Config config = load(R"(
transport:
  type: fake
  port: "${env:BUSQ_TEST_UNSET_PORT:-COM9}"
commands:
  ping:
    request: { cmd: 1 }
    response: { cmd: 2 }
)");

    CHECK(config.transport.port == "COM9");
}

TEST_CASE("a missing environment variable without a fallback is rejected") {
    CHECK_THROWS_AS(load(R"(
transport:
  type: fake
  port: "${env:BUSQ_TEST_UNSET_PORT_X}"
commands:
  ping:
    request: { cmd: 1 }
    response: { cmd: 2 }
)"),
                    busq::BusqError);
}
