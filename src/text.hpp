#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace terracube {

std::string toUtf8(std::wstring_view text);
std::wstring fromUtf8(std::string_view text);
std::string toTerminalText(std::wstring_view text);
std::wstring lowerCase(std::wstring_view text);
std::string formatBytes(std::uint64_t bytes);
std::string formatSignedBytes(std::int64_t bytes);
std::string formatCount(std::uint64_t value);
std::string formatDate(std::int64_t fileTime);
std::string formatTimestamp(std::int64_t fileTime);
std::int64_t toUnixSeconds(std::int64_t fileTime);

}
