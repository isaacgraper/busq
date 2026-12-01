#pragma once

#include "busq/config.hpp"
#include "busq/transport.hpp"

namespace busq {

class FakeTransport final : public Transport {
public:
    explicit FakeTransport(const Config& config);

    [[nodiscard]] TransportReply exchange(const CallRequest& request) override;

private:
    const Config& config_;
};

}  // namespace busq
