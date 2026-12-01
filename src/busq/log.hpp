#pragma once

#include <string_view>

namespace busq {

enum class LogLevel {
    Error,
    Warn,
    Info,
    Debug,
    Trace,
};

void setTraceEnabled(bool enabled);
[[nodiscard]] bool traceEnabled();

void log(LogLevel level, std::string_view message);

}  // namespace busq
