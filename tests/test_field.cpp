#include "busq/error.hpp"
#include "busq/field.hpp"
#include "busq/hex.hpp"

#include <doctest/doctest.h>

#include <cstdint>
#include <string>
#include <vector>

namespace {

busq::FieldSpec makeField(const std::string& name,
                          busq::FieldType type,
                          busq::Endian endian = busq::Endian::Big) {
    busq::FieldSpec field;
    field.name = name;
    field.type = type;
    field.endian = endian;
    return field;
}

}  // namespace

TEST_CASE("u16 round-trips big-endian") {
    const busq::FieldSpec field = makeField("word", busq::FieldType::U16);

    std::vector<std::uint8_t> encoded;
    busq::encodeField(field, std::int64_t{0x1234}, encoded);

    const std::vector<std::uint8_t> expected = {0x12, 0x34};
    CHECK(encoded == expected);

    std::size_t offset = 0;
    const busq::Value decoded = busq::decodeField(field, encoded, offset);
    CHECK(busq::valueAsInt(decoded, "test") == 0x1234);
    CHECK(offset == 2);
}

TEST_CASE("u16 round-trips little-endian") {
    const busq::FieldSpec field =
        makeField("word", busq::FieldType::U16, busq::Endian::Little);

    std::vector<std::uint8_t> encoded;
    busq::encodeField(field, std::int64_t{0x1234}, encoded);

    const std::vector<std::uint8_t> expected = {0x34, 0x12};
    CHECK(encoded == expected);
}

TEST_CASE("signed types decode two's complement") {
    const busq::FieldSpec field = makeField("value", busq::FieldType::I16);
    std::vector<std::uint8_t> bytes = {0xFF, 0xFE};

    std::size_t offset = 0;
    const busq::Value decoded = busq::decodeField(field, bytes, offset);
    CHECK(busq::valueAsInt(decoded, "test") == -2);
}

TEST_CASE("f32 keeps its bit pattern") {
    const busq::FieldSpec field = makeField("value", busq::FieldType::F32);

    std::vector<std::uint8_t> encoded;
    busq::encodeField(field, 1.5, encoded);

    const std::vector<std::uint8_t> expected = {0x3F, 0xC0, 0x00, 0x00};
    CHECK(encoded == expected);

    std::size_t offset = 0;
    const busq::Value decoded = busq::decodeField(field, encoded, offset);
    CHECK(busq::valueAsDouble(decoded, "test") == doctest::Approx(1.5));
}

TEST_CASE("fixed ascii is padded and trailing nul bytes are trimmed") {
    busq::FieldSpec field = makeField("label", busq::FieldType::Ascii);
    field.length = 4;

    std::vector<std::uint8_t> encoded;
    busq::encodeField(field, std::string("ab"), encoded);

    const std::vector<std::uint8_t> expected = {'a', 'b', 0x00, 0x00};
    CHECK(encoded == expected);

    std::size_t offset = 0;
    const busq::Value decoded = busq::decodeField(field, encoded, offset);
    CHECK(busq::valueAsString(decoded, "test") == "ab");
}

TEST_CASE("bytes rest consumes the remaining payload") {
    busq::FieldSpec field = makeField("data", busq::FieldType::Bytes);
    field.rest = true;

    const std::vector<std::uint8_t> payload = {0x01, 0x02, 0x03};
    std::size_t offset = 0;
    const busq::Value decoded = busq::decodeField(field, payload, offset);

    CHECK(offset == payload.size());
    CHECK(busq::valueAsBytes(decoded, "test") == payload);
}

TEST_CASE("encoding enforces the declared width") {
    busq::FieldSpec field = makeField("small", busq::FieldType::U8);

    std::vector<std::uint8_t> encoded;
    CHECK_THROWS_AS(busq::encodeField(field, std::int64_t{256}, encoded), busq::BusqError);
}

TEST_CASE("range validation rejects out-of-range values") {
    busq::FieldSpec field = makeField("target", busq::FieldType::U8);
    field.min_value = 1.0;
    field.max_value = 10.0;

    CHECK_NOTHROW(busq::validateRange(field, std::int64_t{5}));
    CHECK_THROWS_AS(busq::validateRange(field, std::int64_t{0}), busq::BusqError);
    CHECK_THROWS_AS(busq::validateRange(field, std::int64_t{11}), busq::BusqError);
}

TEST_CASE("numbers parse from decimal, hex, binary and octal") {
    CHECK(busq::valueAsInt(busq::parseValue(busq::FieldType::U8, "42"), "test") == 42);
    CHECK(busq::valueAsInt(busq::parseValue(busq::FieldType::U8, "0x2A"), "test") == 42);
    CHECK(busq::valueAsInt(busq::parseValue(busq::FieldType::U8, "0b101010"), "test") == 42);
    CHECK(busq::valueAsInt(busq::parseValue(busq::FieldType::U8, "0o52"), "test") == 42);
}

TEST_CASE("booleans accept common spellings") {
    CHECK(busq::valueAsBool(busq::parseValue(busq::FieldType::Bool, "true"), "test"));
    CHECK(busq::valueAsBool(busq::parseValue(busq::FieldType::Bool, "1"), "test"));
    CHECK_FALSE(busq::valueAsBool(busq::parseValue(busq::FieldType::Bool, "off"), "test"));
}

TEST_CASE("byte strings parse from several shapes") {
    const std::vector<std::uint8_t> expected = {0xAA, 0x55, 0x01};

    CHECK(busq::parseBytes("AA55 01") == expected);
    CHECK(busq::parseBytes("0xAA,0x55,0x01") == expected);
    CHECK(busq::parseBytes("[0xAA, 0x55, 0x01]") == expected);
}
