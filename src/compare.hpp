#pragma once

#include "model.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace terracube {

enum class ChangeState : std::uint8_t { changed, added, removed };

struct Change {
    std::wstring path;
    ChangeState state = ChangeState::changed;
    std::int64_t diskDelta = 0;
    std::int64_t logicalDelta = 0;
    std::uint64_t diskBefore = 0;
    std::uint64_t diskAfter = 0;
};

struct Comparison {
    std::wstring rootBefore;
    std::wstring rootAfter;
    std::int64_t scannedBefore = 0;
    std::int64_t scannedAfter = 0;
    std::int64_t diskDelta = 0;
    std::int64_t logicalDelta = 0;
    std::uint64_t diskBefore = 0;
    std::uint64_t diskAfter = 0;
    std::int64_t fileDelta = 0;
    bool differentRoots = false;
    std::vector<Change> folders;
    std::vector<Change> files;
};

const char* changeStateName(ChangeState state);
Comparison compareScans(const ScanResult& before, const ScanResult& after);

}
