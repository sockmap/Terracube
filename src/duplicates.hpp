#pragma once

#include "hash.hpp"
#include "model.hpp"

#include <cstdint>
#include <vector>

namespace terracube {

struct DuplicateOptions {
    std::uint64_t minimumSize = 4096;
    unsigned threads = 0;
};

struct DuplicateGroup {
    Digest digest{};
    std::uint64_t fileSize = 0;
    std::uint64_t reclaimable = 0;
    std::vector<std::uint32_t> entries;
};

struct DuplicateReport {
    std::vector<DuplicateGroup> groups;
    std::vector<Issue> issues;
    std::uint64_t reclaimable = 0;
    std::uint64_t sameSizeFiles = 0;
    std::uint64_t fullyHashedFiles = 0;
    std::uint64_t bytesRead = 0;
    std::uint64_t cloudFilesSkipped = 0;
    std::uint64_t minimumSize = 0;
};

DuplicateReport findDuplicates(const ScanResult& result, const DuplicateOptions& options = {});

}
