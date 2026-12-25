#include "model.hpp"

#include <algorithm>
#include <limits>

namespace terracube {

std::uint64_t saturatingAdd(std::uint64_t left, std::uint64_t right) {
    const auto highest = std::numeric_limits<std::uint64_t>::max();
    return left > highest - right ? highest : left + right;
}

std::wstring joinPath(std::wstring_view folder, std::wstring_view name) {
    std::wstring joined(folder);
    if (!joined.empty() && joined.back() != L'\\') {
        joined += L'\\';
    }
    joined += name;
    return joined;
}

std::wstring_view ScanResult::name(std::size_t index) const {
    const Entry& entry = entries[index];
    return std::wstring_view(names).substr(static_cast<std::size_t>(entry.nameOffset), entry.nameLength);
}

std::wstring ScanResult::path(std::size_t index) const {
    std::vector<std::size_t> chain;
    for (std::size_t current = index; current != 0; current = entries[current].parent) {
        chain.push_back(current);
    }
    std::wstring built = root;
    for (auto step = chain.rbegin(); step != chain.rend(); ++step) {
        if (!built.empty() && built.back() != L'\\') {
            built += L'\\';
        }
        built += name(*step);
    }
    return built;
}

void computeTotals(ScanResult& result) {
    for (Entry& entry : result.entries) {
        const bool counted = entry.kind == EntryKind::file && !entry.has(flagHardLinkRepeat);
        entry.totalLogical = counted ? entry.logicalSize : 0;
        entry.totalDisk = counted ? entry.diskSize : 0;
        entry.fileCount = entry.kind == EntryKind::file ? 1 : 0;
        entry.directoryCount = 0;
    }
    for (std::size_t index = result.entries.size(); index-- > 1;) {
        const Entry& entry = result.entries[index];
        Entry& parent = result.entries[entry.parent];
        parent.totalLogical = saturatingAdd(parent.totalLogical, entry.totalLogical);
        parent.totalDisk = saturatingAdd(parent.totalDisk, entry.totalDisk);
        parent.fileCount += entry.fileCount;
        parent.directoryCount += entry.directoryCount + (entry.kind == EntryKind::directory ? 1 : 0);
    }
}

const char* issueKindName(IssueKind kind) {
    switch (kind) {
    case IssueKind::unreadableFolder: return "unreadable-folder";
    case IssueKind::partialFolder: return "partial-folder";
    case IssueKind::cloudFolder: return "cloud-folder";
    case IssueKind::unreadableFile: return "unreadable-file";
    case IssueKind::changedFile: return "changed-file";
    }
    return "unknown";
}

const char* issueKindLabel(IssueKind kind) {
    switch (kind) {
    case IssueKind::unreadableFolder: return "Folder not readable";
    case IssueKind::partialFolder: return "Folder only partly listed";
    case IssueKind::cloudFolder: return "Cloud folder not on this PC";
    case IssueKind::unreadableFile: return "File not readable";
    case IssueKind::changedFile: return "File changed while reading";
    }
    return "Unknown";
}

}
