#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace terracube {

enum class EntryKind : std::uint8_t { file = 0, directory = 1, link = 2 };

enum EntryFlag : std::uint16_t {
    flagNone = 0,
    flagHardLinkRepeat = 1 << 0,
    flagHardLinked = 1 << 1,
    flagSparse = 1 << 2,
    flagCompressed = 1 << 3,
    flagCloudOnly = 1 << 4,
    flagUnreadable = 1 << 5,
};
inline constexpr std::uint16_t allFlags = 0x3F;

struct FileId {
    std::uint64_t low = 0;
    std::uint64_t high = 0;
    bool operator==(const FileId&) const = default;
};

struct Entry {
    std::uint64_t nameOffset = 0;
    std::uint32_t nameLength = 0;
    std::uint32_t parent = 0;
    std::uint32_t firstChild = 0;
    std::uint32_t childCount = 0;
    EntryKind kind = EntryKind::file;
    std::uint16_t flags = flagNone;
    std::int64_t modified = 0;
    std::uint64_t logicalSize = 0;
    std::uint64_t diskSize = 0;
    std::uint64_t totalLogical = 0;
    std::uint64_t totalDisk = 0;
    std::uint64_t fileCount = 0;
    std::uint64_t directoryCount = 0;
    FileId id;

    bool has(EntryFlag flag) const { return (flags & flag) != 0; }
};

enum class IssueKind : std::uint8_t {
    unreadableFolder = 0,
    partialFolder = 1,
    cloudFolder = 2,
    unreadableFile = 3,
    changedFile = 4,
};
inline constexpr std::uint8_t issueKindCount = 5;

struct Issue {
    IssueKind kind = IssueKind::unreadableFolder;
    std::uint32_t code = 0;
    std::wstring path;
};

struct ScanResult {
    std::wstring root;
    std::wstring fileSystem;
    std::int64_t scannedAt = 0;
    std::uint64_t durationMs = 0;
    std::vector<Entry> entries;
    std::wstring names;
    std::vector<Issue> issues;

    std::wstring_view name(std::size_t index) const;
    std::wstring path(std::size_t index) const;
    const Entry& rootEntry() const { return entries.front(); }
};

std::uint64_t saturatingAdd(std::uint64_t left, std::uint64_t right);
std::wstring joinPath(std::wstring_view folder, std::wstring_view name);
void computeTotals(ScanResult& result);
const char* issueKindName(IssueKind kind);
const char* issueKindLabel(IssueKind kind);

}
