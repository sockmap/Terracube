#pragma once

#include "analysis.hpp"

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace terracube {

enum class Command {
    help,
    version,
    scan,
    largest,
    types,
    ages,
    duplicates,
    issues,
    compare,
    report,
};

class UsageError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct Arguments {
    Command command = Command::help;
    std::vector<std::wstring> paths;
    bool json = false;
    bool quiet = false;
    bool strict = false;
    bool exactSizes = false;
    bool withDuplicates = false;
    SizeMeasure measure = SizeMeasure::disk;
    std::size_t top = 20;
    std::uint64_t minimumSize = 4096;
    unsigned threads = 0;
    std::size_t treeEntries = 20'000;
    std::wstring savePath;
    std::wstring outputPath;
    std::wstring baselinePath;
};

Arguments parseArguments(const std::vector<std::wstring>& words);
std::uint64_t parseSize(const std::wstring& text);
const char* usageText();

}
