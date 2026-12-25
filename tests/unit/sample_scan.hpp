#pragma once

#include "model.hpp"

#include <string>
#include <vector>

namespace terracube::test {

struct SampleEntry {
    std::wstring name;
    std::uint32_t parent;
    EntryKind kind;
    std::uint64_t size;
    std::uint16_t flags = flagNone;
};

inline constexpr std::int64_t sampleTime = 134'000'000'000'000'000;

inline ScanResult sampleScan(const std::vector<SampleEntry>& items, const std::wstring& root = L"C:\\sample") {
    ScanResult scan;
    scan.root = root;
    scan.fileSystem = L"NTFS";
    scan.scannedAt = sampleTime;
    scan.entries.emplace_back().kind = EntryKind::directory;
    for (const SampleEntry& item : items) {
        Entry entry;
        entry.nameOffset = scan.names.size();
        entry.nameLength = static_cast<std::uint32_t>(item.name.size());
        entry.parent = item.parent;
        entry.kind = item.kind;
        entry.flags = item.flags;
        entry.modified = sampleTime;
        entry.logicalSize = item.size;
        entry.diskSize = item.size;
        scan.names += item.name;
        const auto index = static_cast<std::uint32_t>(scan.entries.size());
        Entry& parent = scan.entries[item.parent];
        parent.firstChild = parent.childCount == 0 ? index : parent.firstChild;
        ++parent.childCount;
        scan.entries.push_back(entry);
    }
    computeTotals(scan);
    return scan;
}

}
