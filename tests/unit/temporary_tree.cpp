#include "temporary_tree.hpp"

#include "output_file.hpp"
#include "windows_api.hpp"

#include <atomic>
#include <filesystem>

namespace terracube::test {

TemporaryTree::TemporaryTree() {
    static std::atomic<unsigned> counter{0};
    const auto name = L"terracube-unit-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++counter);
    const auto folder = std::filesystem::canonical(std::filesystem::temp_directory_path()) / name;
    std::filesystem::create_directory(folder);
    path_ = folder.wstring();
}

TemporaryTree::~TemporaryTree() {
    std::error_code ignored;
    std::filesystem::remove_all(extendedPath(path_), ignored);
}

std::wstring TemporaryTree::at(std::wstring_view relative) const {
    return path_ + L"\\" + std::wstring(relative);
}

std::wstring TemporaryTree::folder(std::wstring_view relative) const {
    std::filesystem::create_directories(extendedPath(at(relative)));
    return at(relative);
}

std::wstring TemporaryTree::file(std::wstring_view relative, std::string_view content) const {
    writeNewFile(at(relative), content);
    return at(relative);
}

std::wstring TemporaryTree::file(std::wstring_view relative, std::size_t size, char fill) const {
    return file(relative, std::string(size, fill));
}

}
