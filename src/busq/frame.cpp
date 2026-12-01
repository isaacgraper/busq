#include "busq/frame.hpp"

#include "busq/error.hpp"
#include "busq/hex.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string>

namespace busq {
namespace {

[[noreturn]] void fail(ErrorKind kind, const std::string& message) {
    throw BusqError(kind, message);
}

std::uint16_t computeCrc16(CrcKind kind, std::span<const std::uint8_t> data) {
    switch (kind) {
    case CrcKind::Crc16Modbus:
        return crc16Modbus(data);
    case CrcKind::Crc16Ccitt:
        return crc16Ccitt(data);
    case CrcKind::None:
    case CrcKind::Xor8:
    case CrcKind::Sum8:
        break;
    }
    return 0;
}

std::uint8_t computeCrc8(CrcKind kind, std::span<const std::uint8_t> data) {
    switch (kind) {
    case CrcKind::Xor8:
        return xor8(data);
    case CrcKind::Sum8:
        return sum8(data);
    case CrcKind::None:
    case CrcKind::Crc16Modbus:
    case CrcKind::Crc16Ccitt:
        break;
    }
    return 0;
}

std::string lowered(std::string_view text) {
    std::string value(text);
    for (char& c : value) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return value;
}

}  // namespace

std::vector<std::uint8_t> encodeFrame(const FramingConfig& config, const Frame& frame) {
    if (config.header.empty()) {
        fail(ErrorKind::Config, "framing.header must not be empty");
    }
    if (frame.payload.size() > 0xFF) {
        fail(ErrorKind::Usage,
             "frame payload is " + std::to_string(frame.payload.size()) +
                 " bytes; the length field is one byte (max 255)");
    }

    std::vector<std::uint8_t> out;
    out.reserve(config.header.size() + 5 + frame.payload.size() + 4 + config.footer.size());
    out.insert(out.end(), config.header.begin(), config.header.end());

    const std::size_t crc_start = out.size();
    if (config.include_version) {
        out.push_back(frame.version);
    }
    if (config.include_seq) {
        out.push_back(frame.seq);
    }
    out.push_back(frame.cmd);
    out.push_back(static_cast<std::uint8_t>(frame.payload.size()));
    out.insert(out.end(), frame.payload.begin(), frame.payload.end());

    const std::span<const std::uint8_t> covered(out.data() + crc_start, out.size() - crc_start);
    if (config.crc == CrcKind::Crc16Modbus || config.crc == CrcKind::Crc16Ccitt) {
        const std::uint16_t value = computeCrc16(config.crc, covered);
        if (config.crc_endian == Endian::Big) {
            out.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
            out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
        } else {
            out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
            out.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
        }
    } else if (config.crc == CrcKind::Xor8 || config.crc == CrcKind::Sum8) {
        out.push_back(computeCrc8(config.crc, covered));
    }

    out.insert(out.end(), config.footer.begin(), config.footer.end());
    return out;
}

Frame decodeFrame(const FramingConfig& config,
                  std::span<const std::uint8_t> data,
                  std::size_t* consumed) {
    if (config.header.empty()) {
        fail(ErrorKind::Config, "framing.header must not be empty");
    }
    if (data.size() < config.header.size() ||
        !std::equal(config.header.begin(), config.header.end(), data.begin())) {
        fail(ErrorKind::Protocol,
             "frame header not found (expected " + toSpacedHex(config.header) + ")");
    }

    std::size_t index = config.header.size();
    const std::size_t crc_start = index;

    auto need = [&](std::size_t count) {
        if (index + count > data.size()) {
            fail(ErrorKind::Protocol, "truncated frame");
        }
    };

    Frame frame;
    if (config.include_version) {
        need(1);
        frame.version = data[index++];
    } else {
        frame.version = config.version;
    }
    if (config.include_seq) {
        need(1);
        frame.seq = data[index++];
    }
    need(1);
    frame.cmd = data[index++];

    need(1);
    const std::size_t payload_size = data[index++];
    const std::size_t crc_bytes = crcSize(config.crc);
    need(payload_size + crc_bytes + config.footer.size());

    frame.payload.assign(data.begin() + static_cast<std::ptrdiff_t>(index),
                         data.begin() + static_cast<std::ptrdiff_t>(index + payload_size));
    index += payload_size;

    const std::span<const std::uint8_t> covered(data.data() + crc_start, index - crc_start);

    if (config.crc == CrcKind::Crc16Modbus || config.crc == CrcKind::Crc16Ccitt) {
        const std::uint16_t expected = computeCrc16(config.crc, covered);
        std::uint16_t actual = 0;
        if (config.crc_endian == Endian::Big) {
            actual = static_cast<std::uint16_t>(
                (static_cast<std::uint16_t>(data[index]) << 8U) | data[index + 1]);
        } else {
            actual = static_cast<std::uint16_t>(
                static_cast<std::uint16_t>(data[index]) |
                (static_cast<std::uint16_t>(data[index + 1]) << 8U));
        }
        index += 2;

        if (actual != expected) {
            char buffer[64];
            std::snprintf(buffer,
                          sizeof(buffer),
                          "CRC mismatch: expected 0x%04X, got 0x%04X",
                          static_cast<unsigned>(expected),
                          static_cast<unsigned>(actual));
            fail(ErrorKind::Protocol, buffer);
        }
    } else if (config.crc == CrcKind::Xor8 || config.crc == CrcKind::Sum8) {
        const std::uint8_t expected = computeCrc8(config.crc, covered);
        const std::uint8_t actual = data[index];
        index += 1;
        if (actual != expected) {
            char buffer[64];
            std::snprintf(buffer,
                          sizeof(buffer),
                          "checksum mismatch: expected 0x%02X, got 0x%02X",
                          static_cast<unsigned>(expected),
                          static_cast<unsigned>(actual));
            fail(ErrorKind::Protocol, buffer);
        }
    }

    if (!config.footer.empty()) {
        if (!std::equal(config.footer.begin(),
                        config.footer.end(),
                        data.begin() + static_cast<std::ptrdiff_t>(index))) {
            fail(ErrorKind::Protocol, "frame footer mismatch");
        }
        index += config.footer.size();
    }

    if (consumed != nullptr) {
        *consumed = index;
    }
    return frame;
}

std::optional<CrcKind> parseCrcKind(std::string_view text) {
    const std::string value = lowered(text);
    if (value == "none" || value == "off") {
        return CrcKind::None;
    }
    if (value == "crc16-modbus" || value == "crc16" || value == "modbus") {
        return CrcKind::Crc16Modbus;
    }
    if (value == "crc16-ccitt" || value == "ccitt") {
        return CrcKind::Crc16Ccitt;
    }
    if (value == "xor8" || value == "xor") {
        return CrcKind::Xor8;
    }
    if (value == "sum8" || value == "sum") {
        return CrcKind::Sum8;
    }
    return std::nullopt;
}

std::string_view crcKindName(CrcKind kind) {
    switch (kind) {
    case CrcKind::None:
        return "none";
    case CrcKind::Crc16Modbus:
        return "crc16-modbus";
    case CrcKind::Crc16Ccitt:
        return "crc16-ccitt";
    case CrcKind::Xor8:
        return "xor8";
    case CrcKind::Sum8:
        return "sum8";
    }
    return "none";
}

std::optional<Endian> parseEndian(std::string_view text) {
    const std::string value = lowered(text);
    if (value == "big" || value == "be") {
        return Endian::Big;
    }
    if (value == "little" || value == "le") {
        return Endian::Little;
    }
    return std::nullopt;
}

std::string_view endianName(Endian endian) {
    return endian == Endian::Big ? "big" : "little";
}

}  // namespace busq
