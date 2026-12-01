#pragma once

#include "busq/config.hpp"

#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace busq {

struct BoundValue {
    const FieldSpec* spec{nullptr};
    Value value;
};

[[nodiscard]] std::vector<BoundValue> bindRequestFields(
    const std::vector<FieldSpec>& fields,
    const std::map<std::string, std::string>& provided,
    const std::string& context);

[[nodiscard]] std::vector<BoundValue> bindResponseFields(
    const std::vector<FieldSpec>& fields,
    const std::map<std::string, Value>& provided,
    const std::string& context);

[[nodiscard]] std::vector<std::uint8_t> encodeFields(
    const std::vector<BoundValue>& values);

[[nodiscard]] std::vector<std::pair<std::string, Value>> decodeFields(
    const std::vector<FieldSpec>& fields,
    std::span<const std::uint8_t> payload);

[[nodiscard]] std::string describeFields(const std::vector<FieldSpec>& fields);

}  // namespace busq
