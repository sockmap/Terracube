#pragma once

#include "model.hpp"
#include "windows_api.hpp"

#include <optional>

namespace terracube {

inline constexpr DWORD shareEverything = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
inline constexpr DWORD cloudAttributes = FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS | FILE_ATTRIBUTE_RECALL_ON_OPEN |
                                         FILE_ATTRIBUTE_OFFLINE;

struct FileSizes {
    std::uint64_t logicalSize = 0;
    std::uint64_t diskSize = 0;
};

std::optional<FileId> readFileId(HANDLE file);
std::optional<FileSizes> readCurrentSizes(const std::wstring& extended);
std::optional<std::uint64_t> readStoredSize(const std::wstring& extended);

}
