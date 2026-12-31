#pragma once

#include "parameters.h"

#include <clap/clap.h>

#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace bandido::internal {

inline bool valid_param(ParamId id) noexcept {
    return param_index(id) >= 0;
}

inline void copy_text(char* destination, std::size_t capacity, const char* source) noexcept {
    if (destination == nullptr || capacity == 0)
        return;
    std::snprintf(destination, capacity, "%s", source != nullptr ? source : "");
}

inline bool text_equals(const char* text, const char* expected) noexcept {
    if (text == nullptr || expected == nullptr)
        return false;
    while (*text == ' ' || *text == '\t')
        ++text;
    while (*text != '\0' && *expected != '\0') {
        const auto a = static_cast<unsigned char>(*text);
        const auto b = static_cast<unsigned char>(*expected);
        if (std::tolower(a) != std::tolower(b))
            return false;
        ++text;
        ++expected;
    }
    if (*expected != '\0')
        return false;
    while (*text == ' ' || *text == '\t')
        ++text;
    return *text == '\0';
}

inline void append_u32(std::vector<std::uint8_t>& data, std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8)
        data.push_back(static_cast<std::uint8_t>(value >> shift));
}

inline void append_u64(std::vector<std::uint8_t>& data, std::uint64_t value) {
    for (int shift = 0; shift < 64; shift += 8)
        data.push_back(static_cast<std::uint8_t>(value >> shift));
}

inline std::uint32_t read_u32(const std::uint8_t* data) noexcept {
    std::uint32_t value = 0;
    for (int shift = 0; shift < 32; shift += 8)
        value |= static_cast<std::uint32_t>(data[shift / 8]) << shift;
    return value;
}

inline std::uint64_t read_u64(const std::uint8_t* data) noexcept {
    std::uint64_t value = 0;
    for (int shift = 0; shift < 64; shift += 8)
        value |= static_cast<std::uint64_t>(data[shift / 8]) << shift;
    return value;
}

inline bool write_all(const clap_ostream* stream, const void* data, std::uint64_t size) noexcept {
    if (stream == nullptr || stream->write == nullptr)
        return false;
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    std::uint64_t offset = 0;
    while (offset < size) {
        const std::int64_t written = stream->write(stream, bytes + offset, size - offset);
        if (written <= 0 || static_cast<std::uint64_t>(written) > size - offset)
            return false;
        offset += static_cast<std::uint64_t>(written);
    }
    return true;
}

inline bool read_all(const clap_istream* stream, void* data, std::uint64_t size) noexcept {
    if (stream == nullptr || stream->read == nullptr)
        return false;
    auto* bytes = static_cast<std::uint8_t*>(data);
    std::uint64_t offset = 0;
    while (offset < size) {
        const std::int64_t read = stream->read(stream, bytes + offset, size - offset);
        if (read <= 0 || static_cast<std::uint64_t>(read) > size - offset)
            return false;
        offset += static_cast<std::uint64_t>(read);
    }
    return true;
}

}
