#include "busq/field.hpp"

#include "busq/hex.hpp"

#include <cctype>
#include <cmath>
#include <cstring>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <type_traits>

namespace busq {
namespace {

std::string fieldContext(const FieldSpec& field) { return "field '" + field.name + "'"; }

[[noreturn]] void fail(ErrorKind kind, const std::string& message) {
    throw BusqError(kind, message);
}

std::int64_t parseIntegerText(std::string_view text) {
    std::string input(text);
    while (!input.empty() && static_cast<unsigned char>(input.front()) <= 0x20) {
        input.erase(input.begin());
    }
    while (!input.empty() && static_cast<unsigned char>(input.back()) <= 0x20) {
        input.pop_back();
    }

    if (input.empty()) {
        fail(ErrorKind::Usage, "empty integer value");
    }

    bool negative = false;
    std::size_t index = 0;
    if (input[0] == '+' || input[0] == '-') {
        negative = input[0] == '-';
        index = 1;
    }

    int base = 10;
    if (index + 1 < input.size() && input[index] == '0') {
        const char prefix = input[index + 1];
        if (prefix == 'x' || prefix == 'X') {
            base = 16;
            index += 2;
        } else if (prefix == 'b' || prefix == 'B') {
            base = 2;
            index += 2;
        } else if (prefix == 'o' || prefix == 'O') {
            base = 8;
            index += 2;
        }
    }

    if (index >= input.size()) {
        fail(ErrorKind::Usage, "invalid integer value '" + input + "'");
    }

    const std::string digits = input.substr(index);
    std::size_t consumed = 0;
    long long magnitude = 0;
    try {
        magnitude = std::stoll(digits, &consumed, base);
    } catch (const std::exception&) {
        fail(ErrorKind::Usage, "invalid integer value '" + input + "'");
    }

    if (consumed != digits.size()) {
        fail(ErrorKind::Usage, "invalid integer value '" + input + "'");
    }

    return negative ? -magnitude : magnitude;
}

void appendUnsigned(std::vector<std::uint8_t>& out,
                    std::uint32_t value,
                    int width,
                    Endian endian) {
    if (endian == Endian::Big) {
        for (int shift = (width - 1) * 8; shift >= 0; shift -= 8) {
            out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFFU));
        }
    } else {
        for (int shift = 0; shift < width * 8; shift += 8) {
            out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFFU));
        }
    }
}

std::uint32_t readUnsigned(std::span<const std::uint8_t> data,
                           std::size_t& offset,
                           int width,
                           Endian endian,
                           const std::string& context) {
    if (offset + static_cast<std::size_t>(width) > data.size()) {
        fail(ErrorKind::Protocol, context + ": truncated frame while reading " +
                                      std::to_string(width) + " byte(s)");
    }

    std::uint32_t value = 0;
    if (endian == Endian::Big) {
        for (int i = 0; i < width; ++i) {
            value = (value << 8U) | data[offset + static_cast<std::size_t>(i)];
        }
    } else {
        for (int i = width - 1; i >= 0; --i) {
            value = (value << 8U) | data[offset + static_cast<std::size_t>(i)];
        }
    }
    offset += static_cast<std::size_t>(width);
    return value;
}

}  // namespace

std::string typeName(FieldType type) {
    switch (type) {
    case FieldType::U8:
        return "u8";
    case FieldType::I8:
        return "i8";
    case FieldType::U16:
        return "u16";
    case FieldType::I16:
        return "i16";
    case FieldType::U32:
        return "u32";
    case FieldType::I32:
        return "i32";
    case FieldType::F32:
        return "f32";
    case FieldType::Bool:
        return "bool";
    case FieldType::Bytes:
        return "bytes";
    case FieldType::Ascii:
        return "ascii";
    }
    return "unknown";
}

std::optional<FieldType> parseType(std::string_view text) {
    const std::string lowered = [&] {
        std::string value(text);
        for (char& c : value) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return value;
    }();

    if (lowered == "u8" || lowered == "uint8") {
        return FieldType::U8;
    }
    if (lowered == "i8" || lowered == "int8") {
        return FieldType::I8;
    }
    if (lowered == "u16" || lowered == "uint16") {
        return FieldType::U16;
    }
    if (lowered == "i16" || lowered == "int16") {
        return FieldType::I16;
    }
    if (lowered == "u32" || lowered == "uint32") {
        return FieldType::U32;
    }
    if (lowered == "i32" || lowered == "int32") {
        return FieldType::I32;
    }
    if (lowered == "f32" || lowered == "float") {
        return FieldType::F32;
    }
    if (lowered == "bool" || lowered == "boolean") {
        return FieldType::Bool;
    }
    if (lowered == "bytes" || lowered == "raw") {
        return FieldType::Bytes;
    }
    if (lowered == "ascii" || lowered == "string") {
        return FieldType::Ascii;
    }
    return std::nullopt;
}

bool isVariable(const FieldSpec& field) {
    return (field.type == FieldType::Bytes || field.type == FieldType::Ascii) &&
           (field.rest || !field.length.has_value());
}

std::size_t fixedSize(const FieldSpec& field) {
    switch (field.type) {
    case FieldType::U8:
    case FieldType::I8:
    case FieldType::Bool:
        return 1;
    case FieldType::U16:
    case FieldType::I16:
        return 2;
    case FieldType::U32:
    case FieldType::I32:
    case FieldType::F32:
        return 4;
    case FieldType::Bytes:
    case FieldType::Ascii:
        if (field.rest) {
            fail(ErrorKind::Config, fieldContext(field) + ": variable field has no fixed size");
        }
        if (!field.length.has_value()) {
            fail(ErrorKind::Config, fieldContext(field) + ": missing length");
        }
        return *field.length;
    }
    return 0;
}

void encodeField(const FieldSpec& field, const Value& value, std::vector<std::uint8_t>& out) {
    const std::string context = fieldContext(field);

    switch (field.type) {
    case FieldType::U8:
    case FieldType::I8:
    case FieldType::U16:
    case FieldType::I16:
    case FieldType::U32:
    case FieldType::I32: {
        const std::int64_t raw = valueAsInt(value, context);
        std::int64_t min_value = 0;
        std::int64_t max_value = 0;
        int width = 0;
        switch (field.type) {
        case FieldType::U8:
            min_value = 0;
            max_value = 0xFF;
            width = 1;
            break;
        case FieldType::I8:
            min_value = std::numeric_limits<std::int8_t>::min();
            max_value = std::numeric_limits<std::int8_t>::max();
            width = 1;
            break;
        case FieldType::U16:
            min_value = 0;
            max_value = 0xFFFF;
            width = 2;
            break;
        case FieldType::I16:
            min_value = std::numeric_limits<std::int16_t>::min();
            max_value = std::numeric_limits<std::int16_t>::max();
            width = 2;
            break;
        case FieldType::U32:
            min_value = 0;
            max_value = 0xFFFFFFFFLL;
            width = 4;
            break;
        case FieldType::I32:
            min_value = std::numeric_limits<std::int32_t>::min();
            max_value = std::numeric_limits<std::int32_t>::max();
            width = 4;
            break;
        default:
            break;
        }

        if (raw < min_value || raw > max_value) {
            fail(ErrorKind::Usage,
                 context + ": value " + std::to_string(raw) + " is out of range");
        }

        appendUnsigned(out, static_cast<std::uint32_t>(raw), width, field.endian);
        return;
    }
    case FieldType::F32: {
        const auto numeric = static_cast<float>(valueAsDouble(value, context));
        std::uint32_t bits = 0;
        std::memcpy(&bits, &numeric, sizeof(bits));
        appendUnsigned(out, bits, 4, field.endian);
        return;
    }
    case FieldType::Bool: {
        out.push_back(valueAsBool(value, context) ? 1U : 0U);
        return;
    }
    case FieldType::Bytes: {
        const auto bytes = valueAsBytes(value, context);
        if (!field.rest && field.length.has_value() && bytes.size() != *field.length) {
            fail(ErrorKind::Usage,
                 context + ": expected " + std::to_string(*field.length) + " byte(s), got " +
                     std::to_string(bytes.size()));
        }
        out.insert(out.end(), bytes.begin(), bytes.end());
        return;
    }
    case FieldType::Ascii: {
        const std::string text = valueAsString(value, context);
        if (field.length.has_value() && !field.rest) {
            if (text.size() > *field.length) {
                fail(ErrorKind::Usage,
                     context + ": string is longer than " + std::to_string(*field.length) +
                         " byte(s)");
            }
            out.insert(out.end(), text.begin(), text.end());
            out.insert(out.end(), *field.length - text.size(), 0U);
        } else {
            out.insert(out.end(), text.begin(), text.end());
        }
        return;
    }
    }
}

Value decodeField(const FieldSpec& field,
                  std::span<const std::uint8_t> data,
                  std::size_t& offset) {
    const std::string context = fieldContext(field);

    switch (field.type) {
    case FieldType::U8:
        return static_cast<std::int64_t>(readUnsigned(data, offset, 1, field.endian, context));
    case FieldType::I8: {
        const auto raw = static_cast<std::uint8_t>(
            readUnsigned(data, offset, 1, field.endian, context));
        return static_cast<std::int64_t>(static_cast<std::int8_t>(raw));
    }
    case FieldType::U16:
        return static_cast<std::int64_t>(readUnsigned(data, offset, 2, field.endian, context));
    case FieldType::I16: {
        const auto raw = static_cast<std::uint16_t>(
            readUnsigned(data, offset, 2, field.endian, context));
        return static_cast<std::int64_t>(static_cast<std::int16_t>(raw));
    }
    case FieldType::U32:
        return static_cast<std::int64_t>(readUnsigned(data, offset, 4, field.endian, context));
    case FieldType::I32: {
        const auto raw =
            static_cast<std::uint32_t>(readUnsigned(data, offset, 4, field.endian, context));
        return static_cast<std::int64_t>(static_cast<std::int32_t>(raw));
    }
    case FieldType::F32: {
        const std::uint32_t bits =
            readUnsigned(data, offset, 4, field.endian, context);
        float numeric = 0.0F;
        std::memcpy(&numeric, &bits, sizeof(numeric));
        return static_cast<double>(numeric);
    }
    case FieldType::Bool:
        return readUnsigned(data, offset, 1, field.endian, context) != 0;
    case FieldType::Bytes: {
        std::size_t count = 0;
        if (field.rest) {
            count = data.size() - offset;
        } else {
            count = fixedSize(field);
        }
        if (offset + count > data.size()) {
            fail(ErrorKind::Protocol, context + ": truncated byte field");
        }
        std::vector<std::uint8_t> bytes(data.begin() + static_cast<std::ptrdiff_t>(offset),
                                        data.begin() +
                                            static_cast<std::ptrdiff_t>(offset + count));
        offset += count;
        return bytes;
    }
    case FieldType::Ascii: {
        std::size_t count = 0;
        if (field.rest) {
            count = data.size() - offset;
        } else {
            count = fixedSize(field);
        }
        if (offset + count > data.size()) {
            fail(ErrorKind::Protocol, context + ": truncated string field");
        }
        std::string text(reinterpret_cast<const char*>(data.data() + offset), count);
        while (!text.empty() && text.back() == '\0') {
            text.pop_back();
        }
        offset += count;
        return text;
    }
    }
    return std::int64_t{0};
}

void validateRange(const FieldSpec& field, const Value& value, ErrorKind kind) {
    if (!field.min_value.has_value() && !field.max_value.has_value()) {
        return;
    }
    if (field.type == FieldType::Bytes || field.type == FieldType::Ascii ||
        field.type == FieldType::Bool) {
        return;
    }

    const double numeric = valueAsDouble(value, fieldContext(field));
    if (field.min_value.has_value() && numeric < *field.min_value) {
        fail(kind,
             fieldContext(field) + ": value " + valueToString(value) + " is below minimum " +
                 valueToString(Value{*field.min_value}));
    }
    if (field.max_value.has_value() && numeric > *field.max_value) {
        fail(kind,
             fieldContext(field) + ": value " + valueToString(value) + " is above maximum " +
                 valueToString(Value{*field.max_value}));
    }
}

Value parseValue(FieldType type, std::string_view text) {
    switch (type) {
    case FieldType::U8:
    case FieldType::I8:
    case FieldType::U16:
    case FieldType::I16:
    case FieldType::U32:
    case FieldType::I32:
        return parseIntegerText(text);
    case FieldType::F32: {
        std::string input(text);
        std::size_t consumed = 0;
        double value = 0.0;
        try {
            value = std::stod(input, &consumed);
        } catch (const std::exception&) {
            fail(ErrorKind::Usage, "invalid number '" + input + "'");
        }
        if (consumed != input.size()) {
            fail(ErrorKind::Usage, "invalid number '" + input + "'");
        }
        return value;
    }
    case FieldType::Bool: {
        std::string input(text);
        for (char& c : input) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        if (input == "true" || input == "1" || input == "on" || input == "yes") {
            return true;
        }
        if (input == "false" || input == "0" || input == "off" || input == "no") {
            return false;
        }
        fail(ErrorKind::Usage, "invalid boolean '" + std::string(text) + "'");
    }
    case FieldType::Bytes:
        return parseBytes(text);
    case FieldType::Ascii:
        return std::string(text);
    }
    return std::int64_t{0};
}

std::int64_t parseIntValue(std::string_view text) { return parseIntegerText(text); }

std::string valueToString(const Value& value) {
    return std::visit(
        [](const auto& item) -> std::string {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, std::int64_t>) {
                return std::to_string(item);
            } else if constexpr (std::is_same_v<T, double>) {
                std::ostringstream stream;
                stream << item;
                return stream.str();
            } else if constexpr (std::is_same_v<T, bool>) {
                return item ? "true" : "false";
            } else if constexpr (std::is_same_v<T, std::string>) {
                return item;
            } else {
                return toHex(item);
            }
        },
        value);
}

nlohmann::json valueToJson(const Value& value) {
    return std::visit(
        [](const auto& item) -> nlohmann::json {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, std::int64_t>) {
                return item;
            } else if constexpr (std::is_same_v<T, double>) {
                return item;
            } else if constexpr (std::is_same_v<T, bool>) {
                return item;
            } else if constexpr (std::is_same_v<T, std::string>) {
                return item;
            } else {
                return toHex(item);
            }
        },
        value);
}

std::int64_t valueAsInt(const Value& value, std::string_view context) {
    if (const auto* number = std::get_if<std::int64_t>(&value)) {
        return *number;
    }
    if (const auto* number = std::get_if<double>(&value)) {
        if (std::floor(*number) != *number) {
            fail(ErrorKind::Usage, std::string(context) + ": expected an integer");
        }
        return static_cast<std::int64_t>(*number);
    }
    if (const auto* boolean = std::get_if<bool>(&value)) {
        return *boolean ? 1 : 0;
    }
    fail(ErrorKind::Usage, std::string(context) + ": expected an integer");
}

double valueAsDouble(const Value& value, std::string_view context) {
    if (const auto* number = std::get_if<double>(&value)) {
        return *number;
    }
    if (const auto* number = std::get_if<std::int64_t>(&value)) {
        return static_cast<double>(*number);
    }
    if (const auto* boolean = std::get_if<bool>(&value)) {
        return *boolean ? 1.0 : 0.0;
    }
    fail(ErrorKind::Usage, std::string(context) + ": expected a number");
}

bool valueAsBool(const Value& value, std::string_view context) {
    if (const auto* boolean = std::get_if<bool>(&value)) {
        return *boolean;
    }
    if (const auto* number = std::get_if<std::int64_t>(&value)) {
        return *number != 0;
    }
    if (const auto* number = std::get_if<double>(&value)) {
        return *number != 0.0;
    }
    fail(ErrorKind::Usage, std::string(context) + ": expected a boolean");
}

std::string valueAsString(const Value& value, std::string_view context) {
    if (const auto* text = std::get_if<std::string>(&value)) {
        return *text;
    }
    fail(ErrorKind::Usage, std::string(context) + ": expected a string");
}

std::vector<std::uint8_t> valueAsBytes(const Value& value, std::string_view context) {
    if (const auto* bytes = std::get_if<std::vector<std::uint8_t>>(&value)) {
        return *bytes;
    }
    fail(ErrorKind::Usage, std::string(context) + ": expected bytes");
}

}  // namespace busq
