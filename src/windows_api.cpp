#include "windows_api.hpp"

#include "text.hpp"

namespace terracube {

namespace {

constexpr std::wstring_view extendedPrefix = L"\\\\?\\";
constexpr std::wstring_view extendedUncPrefix = L"\\\\?\\UNC\\";

std::string systemMessage(std::uint32_t code) {
    wchar_t buffer[512];
    constexpr DWORD options = FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS;
    DWORD length = FormatMessageW(options, nullptr, code, MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US), buffer,
                                  static_cast<DWORD>(std::size(buffer)), nullptr);
    if (length == 0) {
        length = FormatMessageW(options, nullptr, code, 0, buffer, static_cast<DWORD>(std::size(buffer)), nullptr);
    }
    std::wstring_view message(buffer, length);
    while (!message.empty() && (message.back() <= L' ' || message.back() == L'.')) {
        message.remove_suffix(1);
    }
    return toUtf8(message);
}

}

std::string describeError(std::uint32_t code) {
    const std::string message = systemMessage(code);
    return message.empty() ? "Windows error " + std::to_string(code) : message;
}

SystemError::SystemError(const std::string& action, std::uint32_t code)
    : std::runtime_error(action + ": " + describeError(code)), code_(code) {}

std::wstring extendedPath(std::wstring_view path) {
    if (path.starts_with(extendedPrefix)) {
        return std::wstring(path);
    }
    if (path.starts_with(L"\\\\")) {
        return std::wstring(extendedUncPrefix) + std::wstring(path.substr(2));
    }
    return std::wstring(extendedPrefix) + std::wstring(path);
}

std::wstring displayPath(std::wstring_view path) {
    if (path.starts_with(extendedUncPrefix)) {
        return L"\\\\" + std::wstring(path.substr(extendedUncPrefix.size()));
    }
    const bool driveAfterPrefix = path.size() >= extendedPrefix.size() + 2 && path[extendedPrefix.size() + 1] == L':';
    if (path.starts_with(extendedPrefix) && driveAfterPrefix) {
        return std::wstring(path.substr(extendedPrefix.size()));
    }
    return std::wstring(path);
}

std::wstring absolutePath(std::wstring_view input) {
    if (input.empty()) {
        throw std::invalid_argument("The path is empty");
    }
    if (input.starts_with(extendedPrefix)) {
        return std::wstring(input);
    }
    std::wstring requested(input);
    if (requested.size() == 2 && requested[1] == L':') {
        requested += L'\\';
    }
    const DWORD needed = GetFullPathNameW(requested.c_str(), 0, nullptr, nullptr);
    if (needed == 0) {
        throw SystemError("Cannot resolve " + toUtf8(input), GetLastError());
    }
    std::wstring resolved(needed, L'\0');
    const DWORD written = GetFullPathNameW(requested.c_str(), needed, resolved.data(), nullptr);
    if (written == 0 || written >= needed) {
        throw SystemError("Cannot resolve " + toUtf8(input), GetLastError());
    }
    resolved.resize(written);
    return resolved;
}

std::int64_t currentFileTime() {
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    ULARGE_INTEGER value;
    value.LowPart = now.dwLowDateTime;
    value.HighPart = now.dwHighDateTime;
    return static_cast<std::int64_t>(value.QuadPart);
}

void exposeCloudPlaceholders() {
    using SetCompatibilityMode = char(NTAPI*)(char);
    constexpr char exposePlaceholders = 2;
    const HMODULE module = GetModuleHandleW(L"ntdll.dll");
    if (module == nullptr) {
        return;
    }
    const auto address = reinterpret_cast<void*>(GetProcAddress(module, "RtlSetProcessPlaceholderCompatibilityMode"));
    if (address != nullptr) {
        reinterpret_cast<SetCompatibilityMode>(address)(exposePlaceholders);
    }
}

}
