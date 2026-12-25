#include "output_file.hpp"

#include "text.hpp"
#include "windows_api.hpp"

#include <algorithm>

namespace terracube {

namespace {

constexpr std::size_t largestTransfer = 16 * 1024 * 1024;

std::string shownPath(std::wstring_view path) {
    return toUtf8(displayPath(path));
}

}

void requireNewFile(std::wstring_view path) {
    const std::wstring absolute = absolutePath(path);
    if (GetFileAttributesW(extendedPath(absolute).c_str()) != INVALID_FILE_ATTRIBUTES) {
        throw std::invalid_argument(shownPath(absolute) + " already exists. Terracube never overwrites files");
    }
}

void writeNewFile(std::wstring_view path, std::span<const std::uint8_t> bytes) {
    const std::wstring absolute = absolutePath(path);
    const UniqueHandle file(CreateFileW(extendedPath(absolute).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                        FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!file) {
        throw SystemError("Cannot create " + shownPath(absolute), GetLastError());
    }
    while (!bytes.empty()) {
        const auto piece = bytes.first(std::min(bytes.size(), largestTransfer));
        DWORD written = 0;
        if (!WriteFile(file.get(), piece.data(), static_cast<DWORD>(piece.size()), &written, nullptr) || written == 0) {
            throw SystemError("Writing stopped early, " + shownPath(absolute) + " is incomplete", GetLastError());
        }
        bytes = bytes.subspan(written);
    }
}

void writeNewFile(std::wstring_view path, std::string_view text) {
    writeNewFile(path, std::span(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
}

std::vector<std::uint8_t> readWholeFile(std::wstring_view path) {
    const std::wstring absolute = absolutePath(path);
    const UniqueHandle file(CreateFileW(extendedPath(absolute).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                        OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    if (!file) {
        throw SystemError("Cannot open " + shownPath(absolute), GetLastError());
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file.get(), &size)) {
        throw SystemError("Cannot read " + shownPath(absolute), GetLastError());
    }
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size.QuadPart));
    std::size_t filled = 0;
    while (filled < bytes.size()) {
        const DWORD wanted = static_cast<DWORD>(std::min(bytes.size() - filled, largestTransfer));
        DWORD received = 0;
        if (!ReadFile(file.get(), bytes.data() + filled, wanted, &received, nullptr)) {
            throw SystemError("Cannot read " + shownPath(absolute), GetLastError());
        }
        if (received == 0) {
            break;
        }
        filled += received;
    }
    bytes.resize(filled);
    return bytes;
}

}
