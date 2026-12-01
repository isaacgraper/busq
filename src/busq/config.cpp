#include "busq/config.hpp"

#include "busq/error.hpp"
#include "busq/hex.hpp"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>

namespace busq {
namespace {

using namespace std::chrono_literals;

[[noreturn]] void fail(const std::string& path, const std::string& message) {
    throw BusqError(ErrorKind::Config, path + ": " + message);
}

std::string trimCopy(std::string_view text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
        ++begin;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
        --end;
    }
    return std::string(text.substr(begin, end - begin));
}

std::string lowerCopy(std::string_view text) {
    std::string value(text);
    for (char& c : value) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return value;
}

std::string expandEnv(std::string text, const std::string& path) {
    static constexpr std::string_view kPrefix = "${env:";
    std::size_t position = 0;
    while ((position = text.find(kPrefix, position)) != std::string::npos) {
        const std::size_t end = text.find('}', position);
        if (end == std::string::npos) {
            fail(path, "unterminated ${env:...} reference");
        }

        const std::string expression =
            text.substr(position + kPrefix.size(), end - position - kPrefix.size());
        std::string name = expression;
        std::string fallback;
        bool has_fallback = false;
        const std::size_t separator = expression.find(":-");
        if (separator != std::string::npos) {
            name = expression.substr(0, separator);
            fallback = expression.substr(separator + 2);
            has_fallback = true;
        }

        const char* value = std::getenv(name.c_str());
        std::string replacement;
        if (value != nullptr) {
            replacement = value;
        } else if (has_fallback) {
            replacement = fallback;
        } else {
            fail(path, "environment variable '" + name + "' is not set");
        }

        text.replace(position, end - position + 1, replacement);
        position += replacement.size();
    }
    return text;
}

std::string scalarText(const YAML::Node& node, const std::string& path) {
    if (!node.IsScalar()) {
        fail(path, "expected a scalar value");
    }
    return expandEnv(node.Scalar(), path);
}

std::int64_t intNode(const YAML::Node& node, const std::string& path) {
    if (!node.IsScalar()) {
        fail(path, "expected an integer");
    }
    try {
        return parseIntValue(node.Scalar());
    } catch (const BusqError& error) {
        fail(path, error.what());
    }
}

std::uint8_t byteNode(const YAML::Node& node, const std::string& path) {
    const std::int64_t value = intNode(node, path);
    if (value < 0 || value > 0xFF) {
        fail(path, "expected a byte (0..255)");
    }
    return static_cast<std::uint8_t>(value);
}

bool boolNode(const YAML::Node& node, const std::string& path) {
    try {
        return std::get<bool>(parseValue(FieldType::Bool, scalarText(node, path)));
    } catch (const BusqError& error) {
        fail(path, error.what());
    }
}

double doubleNode(const YAML::Node& node, const std::string& path) {
    const std::string text = scalarText(node, path);
    std::size_t consumed = 0;
    try {
        const double value = std::stod(text, &consumed);
        if (consumed != text.size()) {
            fail(path, "invalid number '" + text + "'");
        }
        return value;
    } catch (const BusqError&) {
        throw;
    } catch (const std::exception&) {
        fail(path, "invalid number '" + text + "'");
    }
}

std::chrono::milliseconds durationNode(const YAML::Node& node, const std::string& path) {
    std::string text = lowerCopy(trimCopy(scalarText(node, path)));
    if (text.empty()) {
        fail(path, "expected a duration such as 500ms, 2s or 1m");
    }

    double multiplier = 1.0;
    if (text.size() > 2 && text.compare(text.size() - 2, 2, "ms") == 0) {
        text.resize(text.size() - 2);
    } else if (text.back() == 's') {
        multiplier = 1000.0;
        text.pop_back();
    } else if (text.back() == 'm') {
        multiplier = 60000.0;
        text.pop_back();
    }

    std::size_t consumed = 0;
    try {
        const double value = std::stod(text, &consumed);
        if (consumed != text.size() || value < 0.0) {
            fail(path, "invalid duration");
        }
        return std::chrono::milliseconds(static_cast<std::int64_t>(std::llround(value * multiplier)));
    } catch (const BusqError&) {
        throw;
    } catch (const std::exception&) {
        fail(path, "invalid duration");
    }
}

std::vector<std::uint8_t> bytesNode(const YAML::Node& node, const std::string& path) {
    if (node.IsScalar()) {
        try {
            return parseBytes(scalarText(node, path));
        } catch (const BusqError& error) {
            fail(path, error.what());
        }
    }

    if (node.IsSequence()) {
        std::vector<std::uint8_t> bytes;
        bytes.reserve(node.size());
        for (std::size_t i = 0; i < node.size(); ++i) {
            bytes.push_back(byteNode(node[i], path + "[" + std::to_string(i) + "]"));
        }
        return bytes;
    }

    fail(path, "expected a byte string or a sequence of bytes");
}

Value valueNode(const YAML::Node& node, const FieldSpec& field, const std::string& path) {
    if (field.type == FieldType::Bytes) {
        return bytesNode(node, path);
    }
    if (!node.IsScalar()) {
        fail(path, "expected a scalar value for " + field.name);
    }
    try {
        return parseValue(field.type, scalarText(node, path));
    } catch (const BusqError& error) {
        fail(path, error.what());
    }
}

bool isIntegerType(FieldType type) {
    return type == FieldType::U8 || type == FieldType::I8 || type == FieldType::U16 ||
           type == FieldType::I16 || type == FieldType::U32 || type == FieldType::I32;
}

bool isNumericType(FieldType type) {
    return isIntegerType(type) || type == FieldType::F32;
}

FieldSpec parseField(const YAML::Node& node, const std::string& path) {
    if (!node.IsMap()) {
        fail(path, "expected a field mapping");
    }
    if (!node["name"]) {
        fail(path, "missing name");
    }

    FieldSpec field;
    field.name = scalarText(node["name"], path + ".name");
    if (field.name.empty()) {
        fail(path + ".name", "must not be empty");
    }

    if (!node["type"]) {
        fail(path, "missing type");
    }
    const std::string type_text = lowerCopy(scalarText(node["type"], path + ".type"));
    const auto type = parseType(type_text);
    if (!type.has_value()) {
        fail(path + ".type", "unknown type '" + type_text + "'");
    }
    field.type = *type;

    if (node["endian"]) {
        const std::string endian_text = lowerCopy(scalarText(node["endian"], path + ".endian"));
        const auto endian = parseEndian(endian_text);
        if (!endian.has_value()) {
            fail(path + ".endian", "unknown endianness '" + endian_text + "'");
        }
        field.endian = *endian;
    }

    if (node["length"]) {
        const std::int64_t value = intNode(node["length"], path + ".length");
        if (value <= 0) {
            fail(path + ".length", "must be greater than zero");
        }
        field.length = static_cast<std::size_t>(value);
    }

    if (node["rest"]) {
        field.rest = boolNode(node["rest"], path + ".rest");
    }

    if (node["description"]) {
        field.description = scalarText(node["description"], path + ".description");
    }

    if (node["default"]) {
        field.default_value = valueNode(node["default"], field, path + ".default");
    }

    if (node["const"]) {
        if (!isIntegerType(field.type) && field.type != FieldType::Bool) {
            fail(path + ".const", "only integer and bool fields may be constant");
        }
        field.const_value = intNode(node["const"], path + ".const");
    }

    if (node["match"]) {
        if (!isIntegerType(field.type) && field.type != FieldType::Bool) {
            fail(path + ".match", "only integer and bool fields may be matched");
        }
        field.match_value = intNode(node["match"], path + ".match");
    }

    if (node["min"]) {
        if (!isNumericType(field.type)) {
            fail(path + ".min", "only numeric fields may declare a minimum");
        }
        field.min_value = doubleNode(node["min"], path + ".min");
    }

    if (node["max"]) {
        if (!isNumericType(field.type)) {
            fail(path + ".max", "only numeric fields may declare a maximum");
        }
        field.max_value = doubleNode(node["max"], path + ".max");
    }

    if (field.type == FieldType::Bytes || field.type == FieldType::Ascii) {
        if (field.rest && field.length.has_value()) {
            fail(path, "a rest field must not declare a length");
        }
        if (!field.rest && !field.length.has_value()) {
            fail(path, "bytes and ascii fields need a length or rest: true");
        }
    } else if (field.rest || field.length.has_value()) {
        fail(path, "length and rest are only valid for bytes and ascii fields");
    }

    if (field.default_value.has_value()) {
        try {
            validateRange(field, *field.default_value, ErrorKind::Config);
            std::vector<std::uint8_t> scratch;
            encodeField(field, *field.default_value, scratch);
        } catch (const BusqError& error) {
            fail(path + ".default", error.what());
        }
    }

    if (field.const_value.has_value()) {
        try {
            std::vector<std::uint8_t> scratch;
            encodeField(field, Value{*field.const_value}, scratch);
        } catch (const BusqError& error) {
            fail(path + ".const", error.what());
        }
    }

    if (field.match_value.has_value()) {
        try {
            std::vector<std::uint8_t> scratch;
            encodeField(field, Value{*field.match_value}, scratch);
        } catch (const BusqError& error) {
            fail(path + ".match", error.what());
        }
    }

    return field;
}

std::vector<FieldSpec> parseFields(const YAML::Node& node, const std::string& path) {
    std::vector<FieldSpec> fields;
    if (!node) {
        return fields;
    }
    if (!node.IsSequence()) {
        fail(path, "expected a sequence of fields");
    }

    std::set<std::string> names;
    for (std::size_t i = 0; i < node.size(); ++i) {
        const std::string item_path = path + "[" + std::to_string(i) + "]";
        FieldSpec field = parseField(node[i], item_path);
        if (!names.insert(field.name).second) {
            fail(item_path, "duplicate field name '" + field.name + "'");
        }
        fields.push_back(std::move(field));
    }

    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (fields[i].rest && i + 1 != fields.size()) {
            fail(path + "[" + std::to_string(i) + "]", "a rest field must be last");
        }
    }

    return fields;
}

CommandSpec parseCommand(const std::string& name, const YAML::Node& node, const std::string& path) {
    if (!node.IsMap()) {
        fail(path, "expected a command mapping");
    }

    CommandSpec command;
    command.name = name;

    if (node["description"]) {
        command.description = scalarText(node["description"], path + ".description");
    }

    if (!node["request"]) {
        fail(path, "missing request block");
    }
    if (!node["response"]) {
        fail(path, "missing response block");
    }

    const YAML::Node request = node["request"];
    const YAML::Node response = node["response"];
    if (!request.IsMap() || !response.IsMap()) {
        fail(path, "request and response must be mappings");
    }

    command.request_cmd = request["cmd"] ? byteNode(request["cmd"], path + ".request.cmd") : 0;
    command.response_cmd =
        response["cmd"] ? byteNode(response["cmd"], path + ".response.cmd")
                        : static_cast<std::uint8_t>(command.request_cmd | 0x80U);

    command.request_fields = parseFields(request["fields"], path + ".request.fields");
    command.response_fields = parseFields(response["fields"], path + ".response.fields");

    if (node["timeout"]) {
        command.timeout = durationNode(node["timeout"], path + ".timeout");
    }
    if (node["retries"]) {
        const std::int64_t value = intNode(node["retries"], path + ".retries");
        if (value < 0) {
            fail(path + ".retries", "must not be negative");
        }
        command.retries = static_cast<int>(value);
    }

    return command;
}

FakeResponse parseFakeResponse(const YAML::Node& node,
                               const CommandSpec& command,
                               const std::string& path) {
    if (!node.IsMap()) {
        fail(path, "expected a mapping");
    }

    FakeResponse response;
    if (node["raw"]) {
        response.raw = bytesNode(node["raw"], path + ".raw");
    }
    if (node["fields"]) {
        if (response.raw.has_value()) {
            fail(path, "use either raw or fields, not both");
        }
        if (!node["fields"].IsMap()) {
            fail(path + ".fields", "expected a mapping of field values");
        }
        for (const auto& entry : node["fields"]) {
            const std::string field_name = entry.first.as<std::string>();
            const FieldSpec* spec = nullptr;
            for (const FieldSpec& candidate : command.response_fields) {
                if (candidate.name == field_name) {
                    spec = &candidate;
                    break;
                }
            }
            if (spec == nullptr) {
                fail(path + ".fields." + field_name,
                     "command '" + command.name + "' has no response field with that name");
            }
            response.fields[field_name] =
                valueNode(entry.second, *spec, path + ".fields." + field_name);
        }
    }
    if (node["delay_ms"]) {
        response.delay = durationNode(node["delay_ms"], path + ".delay_ms");
    }
    if (node["cmd"]) {
        response.cmd = byteNode(node["cmd"], path + ".cmd");
    }
    if (!response.raw.has_value() && response.fields.empty()) {
        fail(path, "a fake response needs raw or fields");
    }
    return response;
}

FramingConfig parseFraming(const YAML::Node& node, const std::string& path) {
    FramingConfig framing;
    if (!node.IsMap()) {
        fail(path, "expected a mapping");
    }

    if (node["header"]) {
        framing.header = bytesNode(node["header"], path + ".header");
        if (framing.header.empty()) {
            fail(path + ".header", "must not be empty");
        }
    }
    if (node["footer"]) {
        framing.footer = bytesNode(node["footer"], path + ".footer");
    }
    if (node["version"]) {
        framing.version = byteNode(node["version"], path + ".version");
    }
    if (node["include_version"]) {
        framing.include_version = boolNode(node["include_version"], path + ".include_version");
    }
    if (node["include_seq"]) {
        framing.include_seq = boolNode(node["include_seq"], path + ".include_seq");
    }
    if (node["crc"]) {
        const std::string crc_text = lowerCopy(scalarText(node["crc"], path + ".crc"));
        const auto crc = parseCrcKind(crc_text);
        if (!crc.has_value()) {
            fail(path + ".crc", "unknown checksum '" + crc_text + "'");
        }
        framing.crc = *crc;
    }
    if (node["crc_endian"]) {
        const std::string endian_text =
            lowerCopy(scalarText(node["crc_endian"], path + ".crc_endian"));
        const auto endian = parseEndian(endian_text);
        if (!endian.has_value()) {
            fail(path + ".crc_endian", "unknown endianness '" + endian_text + "'");
        }
        framing.crc_endian = *endian;
    }

    return framing;
}

TransportConfig parseTransport(const YAML::Node& node,
                               const std::map<std::string, CommandSpec>& commands,
                               const std::string& path) {
    if (!node.IsMap()) {
        fail(path, "expected a mapping");
    }
    if (!node["type"]) {
        fail(path, "missing type");
    }

    TransportConfig transport;
    transport.type = lowerCopy(scalarText(node["type"], path + ".type"));
    if (transport.type != "fake" && transport.type != "serial" && transport.type != "tcp" &&
        transport.type != "signalr") {
        fail(path + ".type", "unknown transport '" + transport.type + "'");
    }

    if (node["port"]) {
        transport.port = scalarText(node["port"], path + ".port");
    }
    if (node["baud"]) {
        transport.baud = static_cast<int>(intNode(node["baud"], path + ".baud"));
        if (transport.baud <= 0) {
            fail(path + ".baud", "must be greater than zero");
        }
    }
    if (node["host"]) {
        transport.host = scalarText(node["host"], path + ".host");
    }
    if (node["tcp_port"]) {
        const std::int64_t value = intNode(node["tcp_port"], path + ".tcp_port");
        if (value <= 0 || value > 65535) {
            fail(path + ".tcp_port", "must be between 1 and 65535");
        }
        transport.tcp_port = static_cast<int>(value);
    }
    if (node["url"]) {
        transport.url = scalarText(node["url"], path + ".url");
    }
    if (node["timeout"]) {
        transport.timeout = durationNode(node["timeout"], path + ".timeout");
    }
    if (node["retries"]) {
        const std::int64_t value = intNode(node["retries"], path + ".retries");
        if (value < 0) {
            fail(path + ".retries", "must not be negative");
        }
        transport.retries = static_cast<int>(value);
    }
    if (node["framing"]) {
        transport.framing = parseFraming(node["framing"], path + ".framing");
    }

    if (node["fake"]) {
        const YAML::Node fake = node["fake"];
        if (!fake.IsMap()) {
            fail(path + ".fake", "expected a mapping");
        }
        if (fake["responses"]) {
            if (!fake["responses"].IsMap()) {
                fail(path + ".fake.responses", "expected a mapping");
            }
            for (const auto& entry : fake["responses"]) {
                const std::string command_name = entry.first.as<std::string>();
                const auto command = commands.find(command_name);
                if (command == commands.end()) {
                    fail(path + ".fake.responses." + command_name,
                         "no command named '" + command_name + "'");
                }
                transport.fake_responses[command_name] = parseFakeResponse(
                    entry.second, command->second, path + ".fake.responses." + command_name);
            }
        }
    }

    if (transport.type == "serial" && transport.port.empty()) {
        fail(path + ".port", "serial transport requires a port");
    }
    if (transport.type == "tcp" && (transport.host.empty() || transport.tcp_port == 0)) {
        fail(path, "tcp transport requires host and tcp_port");
    }
    if (transport.type == "signalr" && transport.url.empty()) {
        fail(path + ".url", "signalr transport requires a url");
    }

    return transport;
}

}  // namespace

Config ConfigLoader::fromString(std::string_view text, std::string origin) {
    Config config;
    config.origin = std::move(origin);

    YAML::Node root;
    try {
        root = YAML::Load(std::string(text));
    } catch (const YAML::Exception& error) {
        throw BusqError(ErrorKind::Config, config.origin + ": " + error.what());
    }

    if (!root.IsMap()) {
        throw BusqError(ErrorKind::Config, config.origin + ": root must be a mapping");
    }

    if (root["version"]) {
        config.schema_version = static_cast<int>(intNode(root["version"], config.origin + ": version"));
        if (config.schema_version != 1) {
            throw BusqError(ErrorKind::Config,
                            config.origin + ": unsupported config version " +
                                std::to_string(config.schema_version));
        }
    }

    if (root["name"]) {
        config.name = scalarText(root["name"], config.origin + ": name");
    } else {
        config.name = "unnamed";
    }

    if (!root["commands"]) {
        throw BusqError(ErrorKind::Config, config.origin + ": missing commands block");
    }
    if (!root["commands"].IsMap() || root["commands"].size() == 0) {
        throw BusqError(ErrorKind::Config, config.origin + ": commands must be a non-empty mapping");
    }

    for (const auto& entry : root["commands"]) {
        const std::string name = entry.first.as<std::string>();
        if (name.empty()) {
            throw BusqError(ErrorKind::Config, config.origin + ": empty command name");
        }
        const std::string path = config.origin + ": commands." + name;
        if (config.commands.count(name) != 0) {
            throw BusqError(ErrorKind::Config, path + ": duplicate command name");
        }
        config.commands.emplace(name, parseCommand(name, entry.second, path));
    }

    if (!root["transport"]) {
        throw BusqError(ErrorKind::Config, config.origin + ": missing transport block");
    }

    try {
        config.transport = parseTransport(root["transport"], config.commands,
                                          config.origin + ": transport");
    } catch (const YAML::Exception& error) {
        throw BusqError(ErrorKind::Config, config.origin + ": " + error.what());
    }

    return config;
}

Config ConfigLoader::fromFile(const std::filesystem::path& path) {
    std::ifstream stream(path);
    if (!stream) {
        throw BusqError(ErrorKind::Config, "cannot open config '" + path.string() + "'");
    }

    std::ostringstream buffer;
    buffer << stream.rdbuf();
    return fromString(buffer.str(), path.string());
}

std::string describeTimeout(std::chrono::milliseconds value) {
    if (value.count() % 1000 == 0) {
        return std::to_string(value.count() / 1000) + "s";
    }
    return std::to_string(value.count()) + "ms";
}

}  // namespace busq
