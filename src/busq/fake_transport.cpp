#include "busq/fake_transport.hpp"

#include "busq/command.hpp"
#include "busq/error.hpp"
#include "busq/frame.hpp"
#include "busq/log.hpp"

#include <thread>

namespace busq {

FakeTransport::FakeTransport(const Config& config) : config_(config) {}

TransportReply FakeTransport::exchange(const CallRequest& request) {
    const FramingConfig& framing = config_.transport.framing;

    Frame request_frame = decodeFrame(framing, request.bytes);

    const auto command = config_.commands.find(request.command);
    if (command == config_.commands.end()) {
        throw BusqError(ErrorKind::Config,
                        "fake transport has no command named '" + request.command + "'");
    }

    const auto configured = config_.transport.fake_responses.find(request.command);
    if (configured == config_.transport.fake_responses.end()) {
        throw BusqError(ErrorKind::Config,
                        "no fake response configured for command '" + request.command + "'");
    }

    const FakeResponse& fake = configured->second;
    const CommandSpec& spec = command->second;

    const auto started = std::chrono::steady_clock::now();

    Frame reply;
    if (fake.raw.has_value()) {
        try {
            reply = decodeFrame(framing, *fake.raw);
        } catch (const BusqError& error) {
            throw BusqError(ErrorKind::Config,
                            "fake response for '" + request.command + "' is not a valid frame: " +
                                error.what());
        }
        reply.seq = request_frame.seq;
        if (fake.cmd.has_value()) {
            reply.cmd = *fake.cmd;
        }
    } else {
        const std::string context = "fake response for '" + request.command + "'";
        const auto bound = bindResponseFields(spec.response_fields, fake.fields, context);
        reply.version = framing.version;
        reply.seq = request_frame.seq;
        reply.cmd = fake.cmd.value_or(spec.response_cmd);
        reply.payload = encodeFields(bound);
    }

    if (fake.delay.count() > 0) {
        log(LogLevel::Trace,
            "fake delay " + std::to_string(fake.delay.count()) + " ms for " + request.command);
        std::this_thread::sleep_for(fake.delay);
    }

    TransportReply result;
    result.bytes = encodeFrame(framing, reply);
    result.elapsed =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() -
                                                             started);
    return result;
}

}  // namespace busq
