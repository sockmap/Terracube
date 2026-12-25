#pragma once

#include "analysis.hpp"
#include "compare.hpp"
#include "duplicates.hpp"
#include "json.hpp"
#include "model.hpp"

#include <cstddef>

namespace terracube {

inline constexpr std::size_t unlimited = static_cast<std::size_t>(-1);

void writeSummary(JsonWriter& json, const ScanResult& result);
void writeFolders(JsonWriter& json, const ScanResult& result, SizeMeasure measure, std::size_t limit);
void writeLargest(JsonWriter& json, const ScanResult& result, SizeMeasure measure, std::size_t limit);
void writeTypes(JsonWriter& json, const ScanResult& result, SizeMeasure measure, std::size_t limit);
void writeAges(JsonWriter& json, const ScanResult& result);
void writeIssues(JsonWriter& json, const std::vector<Issue>& issues, std::size_t limit);
void writeDuplicates(JsonWriter& json, const ScanResult& result, const DuplicateReport& report, std::size_t limit);
void writeComparison(JsonWriter& json, const Comparison& comparison, std::size_t limit);

}
