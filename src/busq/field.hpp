#pragma once

#include "busq/error.hpp"

#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace busq {

enum class FieldType {
    U8,
    I8,
    U16,
    I16,
    U32,
    I32,
    F32,
    Bool,
    Bytes,
    Ascii,
};

enum class Endian {
    Big,
    Little,
};

using Value =
    std::variant<std::int64_t, double, bool, std::string, std::vector<std::uint8_t>>;

struct FieldSpec {
    std::string name;
    FieldType type{FieldType::U8};
    Endian endian{Endian::Big};
    std::optional<Value> default_value;
    std::optional<std::int64_t> const_value;
    std::optional<std::int64_t> match_value;
    std::optional<double> min_value;
    std::optional<double> max_value;
    std::optional<std::size_t> length;
    bool rest{false};
    std::string description;
};

[[nodiscard]] std::string typeName(FieldType type);
[[nodiscard]] std::optional<FieldType> parseType(std::string_view text);

[[nodiscard]] bool isVariable(const FieldSpec& field);
[[nodiscard]] std::size_t fixedSize(const FieldSpec& field);

void encodeField(const FieldSpec& field, const Value& value, std::vector<std::uint8_t>& out);
[[nodiscard]] Value decodeField(const FieldSpec& field,
                                std::span<const std::uint8_t> data,
                                std::size_t& offset);
void validateRange(const FieldSpec& field,
                   const Value& value,
                   ErrorKind kind = ErrorKind::Usage);

[[nodiscard]] Value parseValue(FieldType type, std::string_view text);
[[nodiscard]] std::int64_t parseIntValue(std::string_view text);
[[nodiscard]] std::string valueToString(const Value& value);
[[nodiscard]] nlohmann::json valueToJson(const Value& value);

[[nodiscard]] std::int64_t valueAsInt(const Value& value, std::string_view context);
[[nodiscard]] double valueAsDouble(const Value& value, std::string_view context);
[[nodiscard]] bool valueAsBool(const Value& value, std::string_view context);
[[nodiscard]] std::string valueAsString(const Value& value, std::string_view context);
[[nodiscard]] std::vector<std::uint8_t> valueAsBytes(const Value& value,
                                                     std::string_view context);

}  // namespace busq
