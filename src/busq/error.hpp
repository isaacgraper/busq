#pragma once

#include <stdexcept>
#include <string>

namespace busq {

enum class ErrorKind {
    Usage,
    Config,
    Transport,
    Timeout,
    Device,
    Protocol,
};

class BusqError : public std::runtime_error {
public:
    BusqError(ErrorKind kind, const std::string& message)
        : std::runtime_error(message), kind_(kind) {}

    [[nodiscard]] ErrorKind kind() const noexcept { return kind_; }

private:
    ErrorKind kind_;
};

}  // namespace busq
