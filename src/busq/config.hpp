#pragma once

#include "busq/field.hpp"
#include "busq/frame.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace busq {

struct FakeResponse {
    std::optional<std::vector<std::uint8_t>> raw;
    std::map<std::string, Value> fields;
    std::chrono::milliseconds delay{0};
    std::optional<std::uint8_t> cmd;
};

struct TransportConfig {
    std::string type{"fake"};
    std::string port;
    int baud{115200};
    std::string host;
    int tcp_port{0};
    std::string url;
    std::chrono::milliseconds timeout{500};
    int retries{0};
    FramingConfig framing;
    std::map<std::string, FakeResponse> fake_responses;
};

struct CommandSpec {
    std::string name;
    std::string description;
    std::uint8_t request_cmd{0};
    std::uint8_t response_cmd{0x80};
    std::vector<FieldSpec> request_fields;
    std::vector<FieldSpec> response_fields;
    std::optional<std::chrono::milliseconds> timeout;
    std::optional<int> retries;
};

struct Config {
    int schema_version{1};
    std::string name;
    std::string origin;
    TransportConfig transport;
    std::map<std::string, CommandSpec> commands;
};

class ConfigLoader {
public:
    [[nodiscard]] static Config fromFile(const std::filesystem::path& path);
    [[nodiscard]] static Config fromString(std::string_view text,
                                           std::string origin = "<string>");
};

[[nodiscard]] std::string describeTimeout(std::chrono::milliseconds value);

}  // namespace busq
