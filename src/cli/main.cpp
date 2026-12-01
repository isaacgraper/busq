#include "busq/command.hpp"
#include "busq/config.hpp"
#include "busq/error.hpp"
#include "busq/hex.hpp"
#include "busq/log.hpp"
#include "busq/session.hpp"

#include <CLI/CLI.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#ifndef BUSQ_VERSION
#define BUSQ_VERSION "0.0.0"
#endif

namespace {

using busq::BusqError;
using busq::ErrorKind;

int exitCode(ErrorKind kind) {
    switch (kind) {
    case ErrorKind::Usage:
        return 2;
    case ErrorKind::Config:
        return 3;
    case ErrorKind::Transport:
        return 4;
    case ErrorKind::Timeout:
        return 5;
    case ErrorKind::Device:
        return 6;
    case ErrorKind::Protocol:
        return 7;
    }
    return 1;
}

busq::Config loadConfig(const std::string& path) {
    std::filesystem::path file(path);
    if (!std::filesystem::exists(file) && file.parent_path().empty()) {
        const std::filesystem::path fallback = std::filesystem::path("config") / file;
        if (std::filesystem::exists(fallback)) {
            file = fallback;
        }
    }
    return busq::ConfigLoader::fromFile(file);
}

std::map<std::string, std::string> parseAssignments(const std::vector<std::string>& raw) {
    std::map<std::string, std::string> values;
    for (const std::string& entry : raw) {
        const std::size_t separator = entry.find('=');
        if (separator == std::string::npos || separator == 0) {
            throw BusqError(ErrorKind::Usage, "expected FIELD=VALUE, got '" + entry + "'");
        }
        const std::string name = entry.substr(0, separator);
        const std::string value = entry.substr(separator + 1);
        if (!values.emplace(name, value).second) {
            throw BusqError(ErrorKind::Usage, "field '" + name + "' was set more than once");
        }
    }
    return values;
}

std::string hexByte(std::uint8_t value) { return "0x" + busq::toHexByte(value); }

std::string fieldDetail(const busq::FieldSpec& field) {
    std::string text;

    if (field.type == busq::FieldType::Bytes || field.type == busq::FieldType::Ascii) {
        if (field.rest) {
            text += " [rest]";
        } else if (field.length.has_value()) {
            text += " [" + std::to_string(*field.length) + "]";
        }
    }

    if (field.const_value.has_value()) {
        text += " const " + std::to_string(*field.const_value);
    } else if (field.default_value.has_value()) {
        text += " default " + busq::valueToString(*field.default_value);
    }

    if (field.min_value.has_value()) {
        text += " min " + busq::valueToString(busq::Value{*field.min_value});
    }
    if (field.max_value.has_value()) {
        text += " max " + busq::valueToString(busq::Value{*field.max_value});
    }
    if (field.match_value.has_value()) {
        text += " match " + std::to_string(*field.match_value);
    }

    const std::size_t size = busq::isVariable(field) ? 0 : busq::fixedSize(field);
    if (size > 1 && field.endian == busq::Endian::Little) {
        text += " little-endian";
    }

    if (!field.description.empty()) {
        text += "  # " + field.description;
    }

    return text;
}

void printList(const busq::Config& config) {
    std::size_t name_width = 4;
    for (const auto& [name, spec] : config.commands) {
        (void)spec;
        name_width = std::max(name_width, name.size());
    }

    std::cout << std::left << std::setw(static_cast<int>(name_width)) << "NAME" << "  "
              << std::setw(6) << "REQ" << "  " << std::setw(6) << "RESP" << "  "
              << "REQUEST FIELDS\n";

    for (const auto& [name, spec] : config.commands) {
        std::cout << std::left << std::setw(static_cast<int>(name_width)) << name << "  "
                  << std::setw(6) << hexByte(spec.request_cmd) << "  "
                  << std::setw(6) << hexByte(spec.response_cmd) << "  "
                  << busq::describeFields(spec.request_fields) << "\n";
    }
}

void printDescribe(const busq::Config& config, const std::string& name) {
    const auto found = config.commands.find(name);
    if (found == config.commands.end()) {
        throw BusqError(ErrorKind::Usage,
                        "unknown command '" + name + "'; run 'busq list' to see the profile");
    }

    const busq::CommandSpec& spec = found->second;
    std::cout << name;
    if (!spec.description.empty()) {
        std::cout << " - " << spec.description;
    }
    std::cout << "\n";

    std::cout << "  request  " << hexByte(spec.request_cmd) << "  "
              << busq::describeFields(spec.request_fields) << "\n";
    for (const busq::FieldSpec& field : spec.request_fields) {
        std::cout << "    " << field.name << ": " << busq::typeName(field.type)
                  << fieldDetail(field) << "\n";
    }

    std::cout << "  response " << hexByte(spec.response_cmd) << "  "
              << busq::describeFields(spec.response_fields) << "\n";
    for (const busq::FieldSpec& field : spec.response_fields) {
        std::cout << "    " << field.name << ": " << busq::typeName(field.type)
                  << fieldDetail(field) << "\n";
    }

    const auto timeout = spec.timeout.value_or(config.transport.timeout);
    const int retries = spec.retries.value_or(config.transport.retries);
    std::cout << "  timeout  " << busq::describeTimeout(timeout) << "\n";
    std::cout << "  retries  " << retries << "\n";
}

void validateProfile(const busq::Config& config) {
    std::size_t checked = 0;

    for (const auto& [name, spec] : config.commands) {
        const auto configured = config.transport.fake_responses.find(name);
        if (configured == config.transport.fake_responses.end()) {
            continue;
        }

        try {
            if (configured->second.raw.has_value()) {
                (void)busq::decodeFrame(config.transport.framing, *configured->second.raw);
            } else {
                const auto bound = busq::bindResponseFields(
                    spec.response_fields, configured->second.fields,
                    "fake response for '" + name + "'");
                const auto payload = busq::encodeFields(bound);
                (void)busq::decodeFields(spec.response_fields, payload);
            }
            ++checked;
        } catch (const BusqError& error) {
            throw BusqError(ErrorKind::Config,
                            "fake response for '" + name + "': " + error.what());
        }
    }

    std::cout << "profile '" << config.name << "' is valid: " << config.commands.size()
              << " command(s), transport " << config.transport.type << ", " << checked
              << " fake response(s) checked\n";
}

int runCall(const busq::Config& config,
            const std::string& name,
            const std::map<std::string, std::string>& values,
            bool json_output,
            bool show_hex) {
    auto transport = busq::makeTransport(config);
    busq::Session session(config, *transport);
    const busq::CallResult result = session.call(name, values);

    if (json_output) {
        nlohmann::json document;
        document["command"] = result.command;
        document["seq"] = result.seq;
        document["attempts"] = result.attempts;
        document["elapsed_ms"] = result.elapsed.count();

        nlohmann::json fields = nlohmann::json::object();
        for (const auto& [field_name, value] : result.values) {
            fields[field_name] = busq::valueToJson(value);
        }
        document["values"] = std::move(fields);

        if (show_hex) {
            document["request_hex"] = busq::toSpacedHex(result.request_frame);
            document["response_hex"] = busq::toSpacedHex(result.response_frame);
        }

        std::cout << document.dump(2) << "\n";
        return 0;
    }

    std::cout << result.command << ": ok in " << result.elapsed.count() << " ms";
    if (result.attempts > 1) {
        std::cout << " after " << result.attempts << " attempts";
    }
    std::cout << "\n";

    std::size_t name_width = 0;
    for (const auto& [field_name, value] : result.values) {
        (void)value;
        name_width = std::max(name_width, field_name.size());
    }
    for (const auto& [field_name, value] : result.values) {
        std::cout << "  " << std::left << std::setw(static_cast<int>(name_width)) << field_name
                  << " = " << busq::valueToString(value) << "\n";
    }

    if (show_hex) {
        std::cout << "  request  " << busq::toSpacedHex(result.request_frame) << "\n";
        std::cout << "  response " << busq::toSpacedHex(result.response_frame) << "\n";
    }

    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    CLI::App app{"Config-driven communication service for lab hardware", "busq"};
    app.set_version_flag("-V,--version", std::string("busq ") + BUSQ_VERSION);

    std::string config_path = "busq.yaml";
    bool trace = false;
    app.add_option("-c,--config", config_path, "YAML profile to load")
        ->type_name("PATH")
        ->capture_default_str();
    app.add_flag("--trace", trace, "log framing details");

    auto* call = app.add_subcommand("call", "invoke one command and print its response");
    std::string command_name;
    std::vector<std::string> assignments;
    bool json_output = false;
    bool show_hex = false;
    call->add_option("command", command_name, "command name from the profile")->required();
    call->add_option("-s,--set", assignments, "request field as FIELD=VALUE (repeatable)")
        ->type_name("FIELD=VALUE");
    call->add_flag("--json", json_output, "print the response as JSON");
    call->add_flag("--hex", show_hex, "print the request and response frames");

    auto* list = app.add_subcommand("list", "list commands in the profile");

    auto* describe = app.add_subcommand("describe", "show one command in detail");
    std::string describe_name;
    describe->add_option("command", describe_name, "command name")->required();

    auto* validate = app.add_subcommand("validate", "check the profile without opening a device");

    for (CLI::App* sub : {call, list, describe, validate}) {
        sub->fallthrough();
    }
    app.require_subcommand(1);

    CLI11_PARSE(app, argc, argv);

    try {
        busq::setTraceEnabled(trace);
        const busq::Config config = loadConfig(config_path);

        if (app.got_subcommand(call)) {
            return runCall(config, command_name, parseAssignments(assignments), json_output,
                           show_hex);
        }
        if (app.got_subcommand(list)) {
            printList(config);
            return 0;
        }
        if (app.got_subcommand(describe)) {
            printDescribe(config, describe_name);
            return 0;
        }
        if (app.got_subcommand(validate)) {
            validateProfile(config);
            return 0;
        }
        return 0;
    } catch (const BusqError& error) {
        std::cerr << "busq: error: " << error.what() << "\n";
        return exitCode(error.kind());
    } catch (const std::exception& error) {
        std::cerr << "busq: error: " << error.what() << "\n";
        return 1;
    }
}
