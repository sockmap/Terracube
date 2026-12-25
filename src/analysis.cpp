#include "analysis.hpp"

#include "text.hpp"

#include <algorithm>
#include <unordered_map>

namespace terracube {

namespace {

constexpr std::int64_t ticksPerDay = 864'000'000'000;
constexpr std::size_t longestExtension = 16;

struct GroupDefinition {
    TypeGroup group;
    std::wstring_view extensions;
};

constexpr std::array groupDefinitions{
    GroupDefinition{TypeGroup::video, L"mp4 mkv avi mov wmv webm m4v mpg mpeg flv ts m2ts vob 3gp"},
    GroupDefinition{TypeGroup::images,
                    L"jpg jpeg png gif bmp webp tif tiff heic heif avif svg ico psd raw cr2 cr3 nef arw dng xcf"},
    GroupDefinition{TypeGroup::audio, L"mp3 wav flac aac ogg m4a wma opus aiff mid"},
    GroupDefinition{TypeGroup::documents,
                    L"pdf doc docx xls xlsx ppt pptx odt ods odp txt md rtf epub mobi csv tex one"},
    GroupDefinition{TypeGroup::archives,
                    L"zip 7z rar tar gz tgz bz2 xz zst cab iso img vhd vhdx vmdk wim esd nupkg jar whl"},
    GroupDefinition{TypeGroup::programs,
                    L"exe dll sys msi msix appx mui ocx drv cpl scr com lib obj pdb so o a efi pyd node wasm"},
    GroupDefinition{TypeGroup::code,
                    L"c cc cpp cxx h hpp cs java js mjs cjs jsx tsx py rs go rb php html css scss vue swift kt "
                    L"lua sh ps1 psm1 bat cmd sql xml json yaml yml toml ini cfg map"},
    GroupDefinition{TypeGroup::data,
                    L"db sqlite sqlite3 mdb accdb edb dat bin log etl evtx bak dmp cache pak parquet idx pack mof "
                    L"ttf otf ttc woff woff2 nls cat"},
};

const std::unordered_map<std::wstring_view, TypeGroup>& groupsByExtension() {
    static const auto groups = [] {
        std::unordered_map<std::wstring_view, TypeGroup> built;
        for (const auto& [group, extensions] : groupDefinitions) {
            std::wstring_view remaining = extensions;
            while (!remaining.empty()) {
                const std::size_t length = std::min(remaining.find(L' '), remaining.size());
                built.emplace(remaining.substr(0, length), group);
                remaining.remove_prefix(std::min(length + 1, remaining.size()));
            }
        }
        return built;
    }();
    return groups;
}

template <typename Size>
void sortLargestFirst(std::vector<std::uint32_t>& items, Size size) {
    std::ranges::sort(items, [&](std::uint32_t left, std::uint32_t right) {
        const std::uint64_t leftSize = size(left);
        const std::uint64_t rightSize = size(right);
        return leftSize != rightSize ? leftSize > rightSize : left < right;
    });
}

}

void Tally::add(const Entry& entry) {
    ++files;
    logicalSize = saturatingAdd(logicalSize, entry.logicalSize);
    diskSize = saturatingAdd(diskSize, entry.diskSize);
}

std::wstring extensionOf(std::wstring_view name) {
    const std::size_t dot = name.rfind(L'.');
    if (dot == std::wstring_view::npos || dot == 0 || dot + 1 == name.size()) {
        return {};
    }
    const std::wstring_view extension = name.substr(dot + 1);
    const bool plausible =
        extension.size() <= longestExtension && extension.find(L' ') == std::wstring_view::npos;
    return plausible ? lowerCase(extension) : std::wstring{};
}

TypeGroup typeGroupOf(std::wstring_view extension) {
    const auto& groups = groupsByExtension();
    const auto found = groups.find(extension);
    return found == groups.end() ? TypeGroup::other : found->second;
}

const char* typeGroupKey(TypeGroup group) {
    constexpr std::array<const char*, typeGroupCount> keys{"video",    "images", "audio", "documents", "archives",
                                                           "programs", "code",   "data",  "other"};
    return keys[static_cast<std::size_t>(group)];
}

const char* typeGroupLabel(TypeGroup group) {
    constexpr std::array<const char*, typeGroupCount> labels{
        "Video", "Images", "Audio", "Documents", "Archives and disk images", "Programs", "Code and config",
        "Data and logs", "Other"};
    return labels[static_cast<std::size_t>(group)];
}

std::size_t ageBandOf(std::int64_t modified, std::int64_t reference) {
    constexpr std::array<std::int64_t, 5> upperDays{30, 90, 365, 730, 1826};
    constexpr std::size_t unknown = ageBandCount - 1;
    if (modified <= 0 || modified > reference + ticksPerDay) {
        return unknown;
    }
    const std::int64_t days = std::max<std::int64_t>(0, reference - modified) / ticksPerDay;
    const auto band = std::ranges::upper_bound(upperDays, days);
    return static_cast<std::size_t>(band - upperDays.begin());
}

bool isCounted(const Entry& entry) {
    return entry.kind == EntryKind::file && !entry.has(flagHardLinkRepeat);
}

std::uint64_t measuredSize(const Entry& entry, SizeMeasure measure) {
    return measure == SizeMeasure::disk ? entry.totalDisk : entry.totalLogical;
}

Totals countTotals(const ScanResult& result) {
    Totals totals;
    totals.files = result.rootEntry().fileCount;
    totals.folders = result.rootEntry().directoryCount;
    for (const Entry& entry : result.entries) {
        totals.links += entry.kind == EntryKind::link ? 1 : 0;
        if (entry.has(flagHardLinkRepeat)) {
            ++totals.hardLinkRepeats;
            totals.hardLinkRepeatBytes = saturatingAdd(totals.hardLinkRepeatBytes, entry.diskSize);
        }
        if (entry.kind == EntryKind::file) {
            totals.cloudOnlyFiles += entry.has(flagCloudOnly) ? 1 : 0;
            totals.sparseFiles += entry.has(flagSparse) ? 1 : 0;
            totals.compressedFiles += entry.has(flagCompressed) ? 1 : 0;
        }
    }
    return totals;
}

TypeBreakdown breakDownTypes(const ScanResult& result, SizeMeasure measure) {
    TypeBreakdown breakdown;
    std::unordered_map<std::wstring, Tally> byExtension;
    for (std::size_t index = 0; index < result.entries.size(); ++index) {
        if (isCounted(result.entries[index])) {
            byExtension[extensionOf(result.name(index))].add(result.entries[index]);
        }
    }
    for (const auto& [extension, tally] : byExtension) {
        const TypeGroup group = typeGroupOf(extension);
        breakdown.extensions.push_back({extension, group, tally});
        Tally& total = breakdown.groups[static_cast<std::size_t>(group)];
        total.files += tally.files;
        total.logicalSize = saturatingAdd(total.logicalSize, tally.logicalSize);
        total.diskSize = saturatingAdd(total.diskSize, tally.diskSize);
    }
    std::ranges::sort(breakdown.extensions, [&](const ExtensionRow& left, const ExtensionRow& right) {
        const auto size = [&](const ExtensionRow& row) {
            return measure == SizeMeasure::disk ? row.tally.diskSize : row.tally.logicalSize;
        };
        return size(left) != size(right) ? size(left) > size(right) : left.extension < right.extension;
    });
    return breakdown;
}

std::array<Tally, ageBandCount> breakDownAges(const ScanResult& result) {
    std::array<Tally, ageBandCount> bands;
    for (const Entry& entry : result.entries) {
        if (isCounted(entry)) {
            bands[ageBandOf(entry.modified, result.scannedAt)].add(entry);
        }
    }
    return bands;
}

std::vector<std::uint32_t> largestFiles(const ScanResult& result, SizeMeasure measure, std::size_t limit) {
    std::vector<std::uint32_t> files;
    for (std::uint32_t index = 0; index < result.entries.size(); ++index) {
        if (isCounted(result.entries[index])) {
            files.push_back(index);
        }
    }
    sortLargestFirst(files, [&](std::uint32_t index) { return measuredSize(result.entries[index], measure); });
    files.resize(std::min(files.size(), limit));
    return files;
}

std::vector<std::uint32_t> largestChildren(const ScanResult& result, std::uint32_t folder, SizeMeasure measure) {
    const Entry& entry = result.entries[folder];
    std::vector<std::uint32_t> children;
    for (std::uint32_t offset = 0; offset < entry.childCount; ++offset) {
        children.push_back(entry.firstChild + offset);
    }
    sortLargestFirst(children, [&](std::uint32_t index) { return measuredSize(result.entries[index], measure); });
    return children;
}

}
