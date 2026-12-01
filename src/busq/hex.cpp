#include "busq/hex.hpp"

#include "busq/error.hpp"

#include <cctype>
#include <cstdlib>
#include <stdexcept>

namespace busq {
namespace {

int hexDigit(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

bool isHexText(std::string_view text) {
    if (text.empty()) {
        return false;
    }
    for (char c : text) {
        if (hexDigit(c) < 0) {
            return false;
        }
    }
    return true;
}

bool hasHexLetter(std::string_view text) {
    for (char c : text) {
        if (c >= 'a' && c <= 'f') {
            return true;
        }
        if (c >= 'A' && c <= 'F') {
            return true;
        }
    }
    return false;
}

bool hasHexPrefix(std::string_view text) {
    return text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
}

std::string trim(std::string_view text) {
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

std::uint8_t parseDecimalByte(const std::string& token) {
    if (token.empty()) {
        throw BusqError(ErrorKind::Usage, "empty byte value");
    }
    for (char c : token) {
        if (c < '0' || c > '9') {
            throw BusqError(ErrorKind::Usage, "invalid decimal byte '" + token + "'");
        }
    }

    std::size_t consumed = 0;
    unsigned long value = 0;
    try {
        value = std::stoul(token, &consumed, 10);
    } catch (const std::exception&) {
        throw BusqError(ErrorKind::Usage, "invalid byte value '" + token + "'");
    }

    if (consumed != token.size() || value > 0xFF) {
        throw BusqError(ErrorKind::Usage, "invalid byte value '" + token + "'");
    }
    return static_cast<std::uint8_t>(value);
}

void appendHexBytes(const std::string& digits, std::vector<std::uint8_t>& out) {
    if (digits.empty() || !isHexText(digits)) {
        throw BusqError(ErrorKind::Usage, "invalid hex byte sequence '" + digits + "'");
    }

    std::string padded = digits;
    if (padded.size() % 2 != 0) {
        if (padded.size() == 1) {
            padded.insert(padded.begin(), '0');
        } else {
            throw BusqError(ErrorKind::Usage,
                            "hex byte sequence must have an even number of digits: '" + digits +
                                "'");
        }
    }

    out.reserve(out.size() + padded.size() / 2);
    for (std::size_t i = 0; i < padded.size(); i += 2) {
        const int high = hexDigit(padded[i]);
        const int low = hexDigit(padded[i + 1]);
        out.push_back(static_cast<std::uint8_t>((high << 4) | low));
    }
}

std::vector<std::string> splitTokens(const std::string& body) {
    std::vector<std::string> tokens;
    std::string current;
    for (char c : body) {
        if (std::isspace(static_cast<unsigned char>(c)) != 0 || c == ',' || c == ';') {
            if (!current.empty()) {
                tokens.push_back(current);
                current.clear();
            }
            continue;
        }
        current.push_back(c);
    }
    if (!current.empty()) {
        tokens.push_back(current);
    }
    return tokens;
}

}  // namespace

std::string toHex(std::span<const std::uint8_t> bytes) {
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (std::uint8_t byte : bytes) {
        out.push_back(kDigits[(byte >> 4U) & 0x0FU]);
        out.push_back(kDigits[byte & 0x0FU]);
    }
    return out;
}

std::string toHexByte(std::uint8_t byte) {
    static constexpr char kDigits[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(2);
    out.push_back(kDigits[(byte >> 4U) & 0x0FU]);
    out.push_back(kDigits[byte & 0x0FU]);
    return out;
}

std::string toSpacedHex(std::span<const std::uint8_t> bytes) {
    static constexpr char kDigits[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(bytes.size() * 3);
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (i > 0) {
            out.push_back(' ');
        }
        out.push_back(kDigits[(bytes[i] >> 4U) & 0x0FU]);
        out.push_back(kDigits[bytes[i] & 0x0FU]);
    }
    return out;
}

std::vector<std::uint8_t> parseBytes(std::string_view text) {
    std::string body = trim(text);
    if (!body.empty() && body.front() == '[' && body.back() == ']') {
        body = trim(std::string_view(body).substr(1, body.size() - 2));
    }
    if (body.empty()) {
        return {};
    }

    const std::vector<std::string> tokens = splitTokens(body);
    if (tokens.empty()) {
        return {};
    }

    // One token with hex letters or a 0x prefix switches the whole list to hex,
    // so "AA 55" and "0xAA,0x55" behave the same. A list of plain numbers such
    // as "170, 85" stays decimal.
    bool hex_mode = false;
    for (const std::string& token : tokens) {
        if (hasHexLetter(token) || hasHexPrefix(token)) {
            hex_mode = true;
            break;
        }
    }

    std::vector<std::uint8_t> out;
    out.reserve(tokens.size());

    for (std::string token : tokens) {
        if (hasHexPrefix(token)) {
            token.erase(0, 2);
            appendHexBytes(token, out);
        } else if (hex_mode) {
            appendHexBytes(token, out);
        } else {
            out.push_back(parseDecimalByte(token));
        }
    }

    return out;
}

}  // namespace busq
