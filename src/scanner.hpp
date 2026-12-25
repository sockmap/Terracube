#pragma once

#include "model.hpp"

#include <functional>
#include <string_view>

namespace terracube {

struct ScanProgress {
    std::uint64_t files = 0;
    std::uint64_t folders = 0;
};

struct ScanOptions {
    unsigned threads = 0;
    bool exactSizes = false;
    std::function<void(const ScanProgress&)> onProgress;
};

unsigned defaultThreadCount();
ScanResult scanFolder(std::wstring_view folder, const ScanOptions& options = {});

}
