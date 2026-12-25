#pragma once

#include "compare.hpp"
#include "duplicates.hpp"
#include "model.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace terracube {

struct ReportOptions {
    std::size_t treeEntries = 20'000;
    std::size_t listLength = 200;
};

struct ReportContent {
    const ScanResult& scan;
    const DuplicateReport* duplicates = nullptr;
    const Comparison* comparison = nullptr;
};

std::string buildReportData(const ReportContent& content, const ReportOptions& options);
std::string fillTemplate(std::string_view page, std::string_view data);
std::string_view embeddedTemplate();

}
