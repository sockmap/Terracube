#include "report.hpp"

#include "json_sections.hpp"
#include "text.hpp"
#include "windows_api.hpp"

#include <algorithm>
#include <numeric>

namespace terracube {

namespace {

constexpr std::string_view dataSlot = "id=\"terracube-data\" type=\"application/json\">null<";
constexpr std::string_view emptyValue = "null<";
constexpr int templateResource = 101;

struct Remainder {
    std::uint64_t count = 0;
    std::uint64_t diskSize = 0;
    std::uint64_t logicalSize = 0;
};

struct PrunedTree {
    std::vector<std::uint32_t> kept;
    std::vector<std::uint32_t> parents;
    std::vector<Remainder> remainders;
};

std::vector<std::uint32_t> chooseLargest(const ScanResult& result, std::size_t limit) {
    std::vector<std::uint32_t> order(result.entries.size());
    std::iota(order.begin(), order.end(), 0u);
    if (order.size() > limit) {
        const auto weight = [&](std::uint32_t index) {
            return std::max(result.entries[index].totalDisk, result.entries[index].totalLogical);
        };
        const auto heavier = [&](std::uint32_t left, std::uint32_t right) {
            return weight(left) != weight(right) ? weight(left) > weight(right) : left < right;
        };
        std::ranges::nth_element(order, order.begin() + static_cast<std::ptrdiff_t>(limit), heavier);
        order.resize(limit);
        std::ranges::sort(order);
    }
    return order;
}

PrunedTree pruneTree(const ScanResult& result, std::size_t limit) {
    PrunedTree tree;
    tree.kept = chooseLargest(result, std::max<std::size_t>(1, limit));
    constexpr std::uint32_t dropped = UINT32_MAX;
    std::vector<std::uint32_t> position(result.entries.size(), dropped);
    for (std::uint32_t index = 0; index < tree.kept.size(); ++index) {
        position[tree.kept[index]] = index;
        tree.parents.push_back(position[result.entries[tree.kept[index]].parent]);
    }
    tree.remainders.resize(tree.kept.size());
    for (std::size_t index = 1; index < result.entries.size(); ++index) {
        const Entry& entry = result.entries[index];
        const std::uint32_t parent = position[entry.parent];
        if (position[index] == dropped && parent != dropped) {
            Remainder& remainder = tree.remainders[parent];
            ++remainder.count;
            remainder.diskSize = saturatingAdd(remainder.diskSize, entry.totalDisk);
            remainder.logicalSize = saturatingAdd(remainder.logicalSize, entry.totalLogical);
        }
    }
    return tree;
}

template <typename Read>
void writeColumn(JsonWriter& json, std::string_view name, std::size_t count, Read read) {
    json.key(name).beginArray();
    for (std::size_t index = 0; index < count; ++index) {
        json.value(read(index));
    }
    json.endArray();
}

void writeTree(JsonWriter& json, const ScanResult& result, std::size_t limit) {
    const PrunedTree tree = pruneTree(result, limit);
    const std::size_t count = tree.kept.size();
    const auto entry = [&](std::size_t index) -> const Entry& { return result.entries[tree.kept[index]]; };
    json.beginObject().field("totalEntries", result.entries.size());
    writeColumn(json, "names", count, [&](std::size_t index) { return result.name(tree.kept[index]); });
    writeColumn(json, "parents", count, [&](std::size_t index) { return tree.parents[index]; });
    writeColumn(json, "kinds", count, [&](std::size_t index) { return static_cast<int>(entry(index).kind); });
    writeColumn(json, "flags", count, [&](std::size_t index) { return entry(index).flags; });
    writeColumn(json, "disk", count, [&](std::size_t index) { return entry(index).totalDisk; });
    writeColumn(json, "logical", count, [&](std::size_t index) { return entry(index).totalLogical; });
    writeColumn(json, "files", count, [&](std::size_t index) { return entry(index).fileCount; });
    writeColumn(json, "ages", count, [&](std::size_t index) { return ageBandOf(entry(index).modified, result.scannedAt); });
    writeColumn(json, "modified", count, [&](std::size_t index) { return toUnixSeconds(entry(index).modified); });
    writeColumn(json, "groups", count, [&](std::size_t index) {
        return static_cast<int>(typeGroupOf(extensionOf(result.name(tree.kept[index]))));
    });
    json.key("remainders").beginArray();
    for (std::size_t index = 0; index < count; ++index) {
        const Remainder& remainder = tree.remainders[index];
        if (remainder.count > 0) {
            json.beginArray()
                .value(index)
                .value(remainder.count)
                .value(remainder.diskSize)
                .value(remainder.logicalSize)
                .endArray();
        }
    }
    json.endArray().endObject();
}

}

std::string buildReportData(const ReportContent& content, const ReportOptions& options) {
    const std::size_t limit = options.listLength;
    JsonWriter json;
    json.beginObject().field("schema", "terracube/report/1").key("summary");
    writeSummary(json, content.scan);
    json.key("tree");
    writeTree(json, content.scan, options.treeEntries);
    json.key("largest");
    writeLargest(json, content.scan, SizeMeasure::disk, limit);
    json.key("types");
    writeTypes(json, content.scan, SizeMeasure::disk, limit);
    json.key("ages");
    writeAges(json, content.scan);
    json.key("issues");
    writeIssues(json, content.scan.issues, limit);
    if (content.duplicates != nullptr) {
        json.key("duplicates");
        writeDuplicates(json, content.scan, *content.duplicates, limit);
    }
    if (content.comparison != nullptr) {
        json.key("comparison");
        writeComparison(json, *content.comparison, limit);
    }
    json.endObject();
    return json.finish();
}

std::string fillTemplate(std::string_view page, std::string_view data) {
    const std::size_t slot = page.find(dataSlot);
    if (slot == std::string_view::npos) {
        throw std::runtime_error("The report template has no place for scan data");
    }
    const std::size_t valueStart = slot + dataSlot.size() - emptyValue.size();
    const std::size_t valueEnd = slot + dataSlot.size() - 1;
    std::string filled;
    filled.reserve(page.size() + data.size());
    filled += page.substr(0, valueStart);
    filled += data;
    filled += page.substr(valueEnd);
    return filled;
}

std::string_view embeddedTemplate() {
    const HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(templateResource), RT_RCDATA);
    const HGLOBAL loaded = resource == nullptr ? nullptr : LoadResource(nullptr, resource);
    const void* bytes = loaded == nullptr ? nullptr : LockResource(loaded);
    if (bytes == nullptr) {
        throw SystemError("The report template is missing from this build", GetLastError());
    }
    return {static_cast<const char*>(bytes), SizeofResource(nullptr, resource)};
}

}
