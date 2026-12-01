#include "busq/command.hpp"

#include "busq/error.hpp"

#include <set>
#include <sstream>

namespace busq {
namespace {

const FieldSpec* findField(const std::vector<FieldSpec>& fields, const std::string& name) {
    for (const FieldSpec& field : fields) {
        if (field.name == name) {
            return &field;
        }
    }
    return nullptr;
}

void rejectUnknown(const std::vector<FieldSpec>& fields,
                   const std::set<std::string>& provided,
                   const std::string& context) {
    for (const std::string& name : provided) {
        if (findField(fields, name) == nullptr) {
            throw BusqError(ErrorKind::Usage,
                            context + ": unknown field '" + name + "'");
        }
    }
}

Value parseForField(const FieldSpec& field, const std::string& text, const std::string& context) {
    try {
        Value value = parseValue(field.type, text);
        validateRange(field, value, ErrorKind::Usage);
        return value;
    } catch (const BusqError& error) {
        throw BusqError(ErrorKind::Usage,
                        context + ": " + std::string(error.what()));
    }
}

}  // namespace

std::vector<BoundValue> bindRequestFields(
    const std::vector<FieldSpec>& fields,
    const std::map<std::string, std::string>& provided,
    const std::string& context) {
    std::set<std::string> provided_names;
    for (const auto& [name, text] : provided) {
        (void)text;
        provided_names.insert(name);
    }
    rejectUnknown(fields, provided_names, context);

    std::vector<BoundValue> bound;
    bound.reserve(fields.size());

    for (const FieldSpec& field : fields) {
        const auto entry = provided.find(field.name);
        const bool has_value = entry != provided.end();

        Value value;
        if (field.const_value.has_value()) {
            if (has_value) {
                const Value supplied = parseForField(field, entry->second, context);
                if (valueAsInt(supplied, context) != *field.const_value) {
                    throw BusqError(ErrorKind::Usage,
                                    context + ": field '" + field.name +
                                        "' is constant " +
                                        std::to_string(*field.const_value));
                }
            }
            value = Value{*field.const_value};
        } else if (has_value) {
            value = parseForField(field, entry->second, context);
        } else if (field.default_value.has_value()) {
            value = *field.default_value;
        } else {
            throw BusqError(ErrorKind::Usage,
                            context + ": missing value for field '" + field.name +
                                "' (use --set " + field.name + "=...)");
        }

        validateRange(field, value, ErrorKind::Usage);
        bound.push_back(BoundValue{&field, std::move(value)});
    }

    return bound;
}

std::vector<BoundValue> bindResponseFields(
    const std::vector<FieldSpec>& fields,
    const std::map<std::string, Value>& provided,
    const std::string& context) {
    std::set<std::string> provided_names;
    for (const auto& [name, value] : provided) {
        (void)value;
        provided_names.insert(name);
    }
    rejectUnknown(fields, provided_names, context);

    std::vector<BoundValue> bound;
    bound.reserve(fields.size());

    for (const FieldSpec& field : fields) {
        const auto entry = provided.find(field.name);
        Value value;
        if (entry != provided.end()) {
            value = entry->second;
        } else if (field.default_value.has_value()) {
            value = *field.default_value;
        } else {
            throw BusqError(ErrorKind::Config,
                            context + ": fake response is missing field '" + field.name + "'");
        }
        validateRange(field, value, ErrorKind::Config);
        bound.push_back(BoundValue{&field, std::move(value)});
    }

    return bound;
}

std::vector<std::uint8_t> encodeFields(const std::vector<BoundValue>& values) {
    std::vector<std::uint8_t> payload;
    for (const BoundValue& bound : values) {
        if (bound.spec == nullptr) {
            throw BusqError(ErrorKind::Protocol, "internal error: field without a specification");
        }
        encodeField(*bound.spec, bound.value, payload);
    }
    return payload;
}

std::vector<std::pair<std::string, Value>> decodeFields(
    const std::vector<FieldSpec>& fields,
    std::span<const std::uint8_t> payload) {
    std::vector<std::pair<std::string, Value>> values;
    values.reserve(fields.size());

    std::size_t offset = 0;
    for (const FieldSpec& field : fields) {
        Value value = decodeField(field, payload, offset);

        if (field.match_value.has_value()) {
            const std::int64_t actual = valueAsInt(value, "field '" + field.name + "'");
            if (actual != *field.match_value) {
                throw BusqError(ErrorKind::Protocol,
                                "response field '" + field.name + "' is " +
                                    std::to_string(actual) + ", expected " +
                                    std::to_string(*field.match_value));
            }
        }

        validateRange(field, value, ErrorKind::Protocol);
        values.emplace_back(field.name, std::move(value));
    }

    if (offset != payload.size()) {
        throw BusqError(ErrorKind::Protocol,
                        "response has " + std::to_string(payload.size() - offset) +
                            " trailing byte(s)");
    }

    return values;
}

std::string describeFields(const std::vector<FieldSpec>& fields) {
    if (fields.empty()) {
        return "(none)";
    }

    std::ostringstream stream;
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (i > 0) {
            stream << ", ";
        }
        const FieldSpec& field = fields[i];
        stream << field.name << ":" << typeName(field.type);
        if (field.type == FieldType::Bytes || field.type == FieldType::Ascii) {
            if (field.rest) {
                stream << "[rest]";
            } else if (field.length.has_value()) {
                stream << "[" << *field.length << "]";
            }
        }
    }
    return stream.str();
}

}  // namespace busq
