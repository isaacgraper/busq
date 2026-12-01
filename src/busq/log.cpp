#include "busq/log.hpp"

#include <iostream>
#include <string>

namespace busq {
namespace {

bool g_trace_enabled = false;

const char* levelName(LogLevel level) {
    switch (level) {
    case LogLevel::Error:
        return "error";
    case LogLevel::Warn:
        return "warn";
    case LogLevel::Info:
        return "info";
    case LogLevel::Debug:
        return "debug";
    case LogLevel::Trace:
        return "trace";
    }
    return "info";
}

}  // namespace

void setTraceEnabled(bool enabled) { g_trace_enabled = enabled; }

bool traceEnabled() { return g_trace_enabled; }

void log(LogLevel level, std::string_view message) {
    if (level == LogLevel::Trace && !g_trace_enabled) {
        return;
    }

    std::cerr << "busq: " << levelName(level) << ": " << message << '\n';
}

}  // namespace busq
