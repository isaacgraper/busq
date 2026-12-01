#include "busq/command.hpp"
#include "busq/config.hpp"
#include "busq/error.hpp"
#include "busq/fake_transport.hpp"
#include "busq/session.hpp"

#include <doctest/doctest.h>

#include <map>
#include <string>

namespace {

const std::string kProfile = R"(
version: 1
name: session-test
transport:
  type: fake
  timeout: 200ms
  retries: 1
  fake:
    responses:
      ping:
        fields:
          result: 0
          uptime_ms: 1234
commands:
  ping:
    request:
      cmd: 0x00
    response:
      cmd: 0x80
      fields:
        - { name: result, type: u8 }
        - { name: uptime_ms, type: u32, endian: little }
  write:
    request:
      cmd: 0x02
      fields:
        - { name: value, type: u16 }
    response:
      cmd: 0x82
      fields:
        - { name: result, type: u8 }
)";

busq::Config load() { return busq::ConfigLoader::fromString(kProfile, "session-test"); }

const busq::Value* findValue(const busq::CallResult& result, const std::string& name) {
    for (const auto& [field_name, value] : result.values) {
        if (field_name == name) {
            return &value;
        }
    }
    return nullptr;
}

class FlakyTransport final : public busq::Transport {
public:
    explicit FlakyTransport(busq::Transport& inner) : inner_(inner) {}

    busq::TransportReply exchange(const busq::CallRequest& request) override {
        ++calls;
        if (calls == 1) {
            throw busq::BusqError(busq::ErrorKind::Timeout, "simulated timeout");
        }
        return inner_.exchange(request);
    }

    int calls{0};

private:
    busq::Transport& inner_;
};

}  // namespace

TEST_CASE("a call encodes a request and decodes the fake reply") {
    const busq::Config config = load();
    busq::FakeTransport transport(config);
    busq::Session session(config, transport);

    const busq::CallResult result = session.call("ping", {});

    CHECK(result.command == "ping");
    CHECK(result.seq == 0);
    CHECK(result.attempts == 1);
    CHECK(result.request_frame.size() > 2);
    CHECK(result.request_frame[0] == 0xAA);
    CHECK(result.request_frame[1] == 0x55);
    CHECK(!result.response_frame.empty());
    REQUIRE(result.values.size() == 2);

    const busq::Value* value = findValue(result, "result");
    REQUIRE(value != nullptr);
    CHECK(busq::valueAsInt(*value, "result") == 0);

    const busq::Value* uptime = findValue(result, "uptime_ms");
    REQUIRE(uptime != nullptr);
    CHECK(busq::valueAsInt(*uptime, "uptime_ms") == 1234);
}

TEST_CASE("sequence numbers advance per call") {
    const busq::Config config = load();
    busq::FakeTransport transport(config);
    busq::Session session(config, transport);

    CHECK(session.call("ping", {}).seq == 0);
    CHECK(session.call("ping", {}).seq == 1);
    CHECK(session.call("ping", {}).seq == 2);
}

TEST_CASE("an unknown command is a usage error") {
    const busq::Config config = load();
    busq::FakeTransport transport(config);
    busq::Session session(config, transport);

    CHECK_THROWS_AS(session.call("nope", {}), busq::BusqError);
}

TEST_CASE("a missing required field is a usage error") {
    const busq::Config config = load();
    busq::FakeTransport transport(config);
    busq::Session session(config, transport);

    CHECK_THROWS_AS(session.call("write", {}), busq::BusqError);
}

TEST_CASE("a retry is attempted after a timeout") {
    const busq::Config config = load();
    busq::FakeTransport inner(config);
    FlakyTransport flaky(inner);
    busq::Session session(config, flaky);

    const busq::CallResult result = session.call("ping", {});

    CHECK(flaky.calls == 2);
    CHECK(result.attempts == 2);
}

TEST_CASE("retries stop after the configured budget") {
    busq::Config config = load();
    config.transport.retries = 0;
    const busq::Config frozen = config;

    busq::FakeTransport inner(frozen);
    FlakyTransport flaky(inner);
    busq::Session session(frozen, flaky);

    CHECK_THROWS_AS(session.call("ping", {}), busq::BusqError);
    CHECK(flaky.calls == 1);
}
