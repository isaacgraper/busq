#include "busq/session.hpp"

#include "busq/command.hpp"
#include "busq/error.hpp"
#include "busq/fake_transport.hpp"
#include "busq/frame.hpp"
#include "busq/hex.hpp"
#include "busq/log.hpp"

namespace busq {
namespace {

std::uint8_t nextSequence(std::uint8_t& counter) {
    const std::uint8_t value = counter;
    counter = static_cast<std::uint8_t>(counter + 1U);
    return value;
}

}  // namespace

Session::Session(const Config& config, Transport& transport)
    : config_(config), transport_(transport) {}

CallResult Session::call(const std::string& command,
                         const std::map<std::string, std::string>& values) {
    const auto found = config_.commands.find(command);
    if (found == config_.commands.end()) {
        throw BusqError(ErrorKind::Usage,
                        "unknown command '" + command + "'; run 'busq list' to see the profile");
    }

    const CommandSpec& spec = found->second;
    const std::string context = "command '" + command + "'";

    const auto bound = bindRequestFields(spec.request_fields, values, context);
    const auto payload = encodeFields(bound);

    const auto timeout = spec.timeout.value_or(config_.transport.timeout);
    const int retries = spec.retries.value_or(config_.transport.retries);
    const FramingConfig& framing = config_.transport.framing;

    Frame request;
    request.version = framing.version;
    request.seq = framing.include_seq ? nextSequence(next_seq_) : 0;
    request.cmd = spec.request_cmd;
    request.payload = payload;

    CallResult result;
    result.command = command;
    result.seq = request.seq;
    result.request_frame = encodeFrame(framing, request);

    std::string last_error;
    ErrorKind last_kind = ErrorKind::Timeout;

    for (int attempt = 1; attempt <= retries + 1; ++attempt) {
        result.attempts = attempt;
        const auto started = std::chrono::steady_clock::now();

        try {
            const TransportReply reply =
                transport_.exchange(CallRequest{command, result.request_frame, timeout});
            result.elapsed += std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - started);
            result.response_frame = reply.bytes;

            const Frame frame = decodeFrame(framing, reply.bytes);
            if (framing.include_seq && frame.seq != request.seq) {
                throw BusqError(ErrorKind::Protocol,
                                context + ": reply sequence " + std::to_string(frame.seq) +
                                    " does not match request sequence " +
                                    std::to_string(request.seq));
            }
            if (frame.cmd != spec.response_cmd) {
                throw BusqError(ErrorKind::Protocol,
                                context + ": reply command 0x" + toHexByte(frame.cmd) +
                                    " does not match expected 0x" +
                                    toHexByte(spec.response_cmd));
            }

            result.values = decodeFields(spec.response_fields, frame.payload);
            return result;
        } catch (const BusqError& error) {
            result.elapsed += std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - started);

            if (error.kind() == ErrorKind::Config) {
                throw;
            }

            last_error = error.what();
            last_kind = error.kind();

            if (attempt <= retries) {
                log(LogLevel::Warn,
                    context + ": attempt " + std::to_string(attempt) + " of " +
                        std::to_string(retries + 1) + " failed: " + last_error + "; retrying");
            }
        }
    }

    throw BusqError(last_kind,
                    context + ": failed after " + std::to_string(retries + 1) +
                        " attempt(s): " + last_error);
}

std::unique_ptr<Transport> makeTransport(const Config& config) {
    const std::string& type = config.transport.type;

    if (type == "fake") {
        return std::make_unique<FakeTransport>(config);
    }

    throw BusqError(ErrorKind::Config,
                    "transport '" + type +
                        "' is not part of this build yet; phase 1 supports 'fake' only");
}

}  // namespace busq
