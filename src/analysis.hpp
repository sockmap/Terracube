#pragma once

#include "model.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace terracube {

enum class SizeMeasure { disk, logical };

enum class TypeGroup : std::uint8_t {
    video,
    images,
    audio,
    documents,
    archives,
    programs,
    code,
    data,
    other,
};
inline constexpr std::size_t typeGroupCount = 9;

struct Tally {
    std::uint64_t files = 0;
    std::uint64_t logicalSize = 0;
    std::uint64_t diskSize = 0;

    void add(const Entry& entry);
};

struct ExtensionRow {
    std::wstring extension;
    TypeGroup group = TypeGroup::other;
    Tally tally;
};

struct TypeBreakdown {
    std::vector<ExtensionRow> extensions;
    std::array<Tally, typeGroupCount> groups;
};

struct AgeBand {
    const char* key;
    const char* label;
};
inline constexpr std::size_t ageBandCount = 7;
inline constexpr std::array<AgeBand, ageBandCount> ageBands{{
    {"under-30-days", "Under 30 days"},
    {"30-to-90-days", "30 to 90 days"},
    {"90-days-to-1-year", "90 days to 1 year"},
    {"1-to-2-years", "1 to 2 years"},
    {"2-to-5-years", "2 to 5 years"},
    {"over-5-years", "Over 5 years"},
    {"unknown", "Unknown date"},
}};

struct Totals {
    std::uint64_t files = 0;
    std::uint64_t folders = 0;
    std::uint64_t links = 0;
    std::uint64_t hardLinkRepeats = 0;
    std::uint64_t hardLinkRepeatBytes = 0;
    std::uint64_t cloudOnlyFiles = 0;
    std::uint64_t sparseFiles = 0;
    std::uint64_t compressedFiles = 0;
};

std::wstring extensionOf(std::wstring_view name);
TypeGroup typeGroupOf(std::wstring_view extension);
const char* typeGroupKey(TypeGroup group);
const char* typeGroupLabel(TypeGroup group);
std::size_t ageBandOf(std::int64_t modified, std::int64_t reference);
bool isCounted(const Entry& entry);
std::uint64_t measuredSize(const Entry& entry, SizeMeasure measure);

Totals countTotals(const ScanResult& result);
TypeBreakdown breakDownTypes(const ScanResult& result, SizeMeasure measure);
std::array<Tally, ageBandCount> breakDownAges(const ScanResult& result);
std::vector<std::uint32_t> largestFiles(const ScanResult& result, SizeMeasure measure, std::size_t limit);
std::vector<std::uint32_t> largestChildren(const ScanResult& result, std::uint32_t folder, SizeMeasure measure);

}
