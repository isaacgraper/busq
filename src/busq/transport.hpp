#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace busq {

struct CallRequest {
    std::string command;
    std::vector<std::uint8_t> bytes;
    std::chrono::milliseconds timeout{500};
};

struct TransportReply {
    std::vector<std::uint8_t> bytes;
    std::chrono::milliseconds elapsed{0};
};

class Transport {
public:
    virtual ~Transport() = default;

    [[nodiscard]] virtual TransportReply exchange(const CallRequest& request) = 0;
};

}  // namespace busq
