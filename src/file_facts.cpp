#include "file_facts.hpp"

#include <cstring>

namespace terracube {

std::optional<FileId> readFileId(HANDLE file) {
    FILE_ID_INFO info{};
    if (GetFileInformationByHandleEx(file, FileIdInfo, &info, sizeof(info))) {
        FileId id;
        static_assert(sizeof(info.FileId) == sizeof(FileId));
        std::memcpy(&id, &info.FileId, sizeof(id));
        return id;
    }
    BY_HANDLE_FILE_INFORMATION basic{};
    if (!GetFileInformationByHandle(file, &basic)) {
        return std::nullopt;
    }
    return FileId{(static_cast<std::uint64_t>(basic.nFileIndexHigh) << 32) | basic.nFileIndexLow, 0};
}

std::optional<std::uint64_t> readStoredSize(const std::wstring& extended) {
    DWORD high = 0;
    SetLastError(ERROR_SUCCESS);
    const DWORD low = GetCompressedFileSizeW(extended.c_str(), &high);
    if (low == INVALID_FILE_SIZE && GetLastError() != ERROR_SUCCESS) {
        return std::nullopt;
    }
    return (static_cast<std::uint64_t>(high) << 32) | low;
}

std::optional<FileSizes> readCurrentSizes(const std::wstring& extended) {
    constexpr DWORD options = FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_OPEN_NO_RECALL;
    const UniqueHandle file(
        CreateFileW(extended.c_str(), FILE_READ_ATTRIBUTES, shareEverything, nullptr, OPEN_EXISTING, options, nullptr));
    if (!file) {
        return std::nullopt;
    }
    FILE_STANDARD_INFO standard{};
    if (!GetFileInformationByHandleEx(file.get(), FileStandardInfo, &standard, sizeof(standard))) {
        return std::nullopt;
    }
    return FileSizes{static_cast<std::uint64_t>(standard.EndOfFile.QuadPart),
                     static_cast<std::uint64_t>(standard.AllocationSize.QuadPart)};
}

}
