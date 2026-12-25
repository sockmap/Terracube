#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace terracube::test {

class TemporaryTree {
public:
    TemporaryTree();
    ~TemporaryTree();
    TemporaryTree(const TemporaryTree&) = delete;
    TemporaryTree& operator=(const TemporaryTree&) = delete;

    const std::wstring& path() const { return path_; }
    std::wstring at(std::wstring_view relative) const;
    std::wstring folder(std::wstring_view relative) const;
    std::wstring file(std::wstring_view relative, std::string_view content) const;
    std::wstring file(std::wstring_view relative, std::size_t size, char fill) const;

private:
    std::wstring path_;
};

}
