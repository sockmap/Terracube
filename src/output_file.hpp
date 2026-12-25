#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace terracube {

void requireNewFile(std::wstring_view path);
void writeNewFile(std::wstring_view path, std::span<const std::uint8_t> bytes);
void writeNewFile(std::wstring_view path, std::string_view text);
std::vector<std::uint8_t> readWholeFile(std::wstring_view path);

}
