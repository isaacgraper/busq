#pragma once

#include "busq/config.hpp"
#include "busq/transport.hpp"

#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace busq {

struct CallResult {
    std::string command;
    std::uint8_t seq{0};
    int attempts{1};
    std::chrono::milliseconds elapsed{0};
    std::vector<std::uint8_t> request_frame;
    std::vector<std::uint8_t> response_frame;
    std::vector<std::pair<std::string, Value>> values;
};

/// Binds one YAML command to one transport exchange.
///
/// A session owns request correlation: it allocates the sequence number,
/// builds the frame, applies retries, and validates the reply before decoding
/// it into named values.
class Session {
public:
    Session(const Config& config, Transport& transport);

    [[nodiscard]] CallResult call(const std::string& command,
                                  const std::map<std::string, std::string>& values);

    [[nodiscard]] const Config& config() const noexcept { return config_; }

private:
    const Config& config_;
    Transport& transport_;
    std::uint8_t next_seq_{0};
};

/// Build a transport from the YAML profile.
///
/// Phase 1 ships the fake transport only; serial, tcp and signalr are rejected
/// with a clear message until they are implemented.
[[nodiscard]] std::unique_ptr<Transport> makeTransport(const Config& config);

}  // namespace busq
