#include "text.hpp"

#include "windows_api.hpp"

#include <array>
#include <cstdio>

namespace terracube {

namespace {

constexpr std::int64_t ticksPerSecond = 10'000'000;
constexpr std::int64_t unixEpochSeconds = 11'644'473'600;
constexpr wchar_t replacementCharacter = 0xFFFD;

bool isHighSurrogate(wchar_t unit) {
    return unit >= 0xD800 && unit <= 0xDBFF;
}

bool isLowSurrogate(wchar_t unit) {
    return unit >= 0xDC00 && unit <= 0xDFFF;
}

bool isUnsafeForTerminal(wchar_t unit) {
    const bool control = unit < 0x20 || (unit >= 0x7F && unit <= 0x9F);
    const bool bidirectional = (unit >= 0x202A && unit <= 0x202E) || (unit >= 0x2066 && unit <= 0x2069);
    const bool lineBreak = unit == 0x2028 || unit == 0x2029;
    return control || bidirectional || lineBreak || unit == 0x200E || unit == 0x200F;
}

void appendCodePoint(std::string& output, std::uint32_t codePoint) {
    if (codePoint < 0x80) {
        output += static_cast<char>(codePoint);
    } else if (codePoint < 0x800) {
        output += static_cast<char>(0xC0 | (codePoint >> 6));
        output += static_cast<char>(0x80 | (codePoint & 0x3F));
    } else if (codePoint < 0x10000) {
        output += static_cast<char>(0xE0 | (codePoint >> 12));
        output += static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F));
        output += static_cast<char>(0x80 | (codePoint & 0x3F));
    } else {
        output += static_cast<char>(0xF0 | (codePoint >> 18));
        output += static_cast<char>(0x80 | ((codePoint >> 12) & 0x3F));
        output += static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F));
        output += static_cast<char>(0x80 | (codePoint & 0x3F));
    }
}

bool toSystemTime(std::int64_t fileTime, SYSTEMTIME& converted) {
    if (fileTime <= 0) {
        return false;
    }
    ULARGE_INTEGER value;
    value.QuadPart = static_cast<ULONGLONG>(fileTime);
    const FILETIME parts{value.LowPart, value.HighPart};
    return FileTimeToSystemTime(&parts, &converted) != FALSE;
}

}

std::string toUtf8(std::wstring_view text) {
    std::string output;
    output.reserve(text.size());
    for (std::size_t index = 0; index < text.size(); ++index) {
        const wchar_t unit = text[index];
        if (isHighSurrogate(unit) && index + 1 < text.size() && isLowSurrogate(text[index + 1])) {
            const std::uint32_t high = static_cast<std::uint32_t>(unit) - 0xD800;
            const std::uint32_t low = static_cast<std::uint32_t>(text[++index]) - 0xDC00;
            appendCodePoint(output, 0x10000 + (high << 10) + low);
        } else if (isHighSurrogate(unit) || isLowSurrogate(unit)) {
            appendCodePoint(output, replacementCharacter);
        } else {
            appendCodePoint(output, unit);
        }
    }
    return output;
}

std::wstring fromUtf8(std::string_view text) {
    if (text.empty()) {
        return {};
    }
    const int size = static_cast<int>(text.size());
    const int needed = MultiByteToWideChar(CP_UTF8, 0, text.data(), size, nullptr, 0);
    std::wstring output(static_cast<std::size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), size, output.data(), needed);
    return output;
}

std::string toTerminalText(std::wstring_view text) {
    std::wstring safe(text);
    for (wchar_t& unit : safe) {
        if (isUnsafeForTerminal(unit)) {
            unit = replacementCharacter;
        }
    }
    return toUtf8(safe);
}

std::wstring lowerCase(std::wstring_view text) {
    if (text.empty()) {
        return {};
    }
    std::wstring lowered(text.size(), L'\0');
    const int size = static_cast<int>(text.size());
    const int written = LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, text.data(), size, lowered.data(), size,
                                      nullptr, nullptr, 0);
    return written == size ? lowered : std::wstring(text);
}

std::string formatBytes(std::uint64_t bytes) {
    if (bytes < 1024) {
        return std::to_string(bytes) + " B";
    }
    constexpr std::array units{"KiB", "MiB", "GiB", "TiB", "PiB", "EiB"};
    double value = static_cast<double>(bytes) / 1024.0;
    std::size_t unit = 0;
    while (value >= 1023.95 && unit + 1 < units.size()) {
        value /= 1024.0;
        ++unit;
    }
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.1f %s", value, units[unit]);
    return buffer;
}

std::string formatSignedBytes(std::int64_t bytes) {
    if (bytes == 0) {
        return "0 B";
    }
    const std::uint64_t magnitude = bytes < 0 ? 0 - static_cast<std::uint64_t>(bytes) : static_cast<std::uint64_t>(bytes);
    return (bytes < 0 ? "-" : "+") + formatBytes(magnitude);
}

std::string formatCount(std::uint64_t value) {
    std::string digits = std::to_string(value);
    for (std::size_t position = digits.size(); position > 3;) {
        position -= 3;
        digits.insert(position, 1, ',');
    }
    return digits;
}

std::string formatDate(std::int64_t fileTime) {
    SYSTEMTIME time;
    if (!toSystemTime(fileTime, time)) {
        return "unknown";
    }
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%04u-%02u-%02u", time.wYear, time.wMonth, time.wDay);
    return buffer;
}

std::string formatTimestamp(std::int64_t fileTime) {
    SYSTEMTIME time;
    if (!toSystemTime(fileTime, time)) {
        return "unknown";
    }
    char buffer[48];
    std::snprintf(buffer, sizeof(buffer), "%04u-%02u-%02uT%02u:%02u:%02uZ", time.wYear, time.wMonth, time.wDay,
                  time.wHour, time.wMinute, time.wSecond);
    return buffer;
}

std::int64_t toUnixSeconds(std::int64_t fileTime) {
    return fileTime <= 0 ? 0 : fileTime / ticksPerSecond - unixEpochSeconds;
}

}
