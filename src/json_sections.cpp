#include "json_sections.hpp"

#include "text.hpp"
#include "windows_api.hpp"

#include <algorithm>

namespace terracube {

namespace {

template <typename Items, typename WriteItem>
void writeList(JsonWriter& json, const Items& items, std::size_t limit, WriteItem writeItem) {
    json.beginObject().field("total", items.size()).key("items").beginArray();
    const std::size_t shown = std::min(items.size(), limit);
    for (std::size_t index = 0; index < shown; ++index) {
        writeItem(items[index]);
    }
    json.endArray().endObject();
}

void writeTally(JsonWriter& json, const Tally& tally) {
    json.field("files", tally.files).field("diskSize", tally.diskSize).field("logicalSize", tally.logicalSize);
}

void writeChange(JsonWriter& json, const Change& change) {
    json.beginObject()
        .field("path", change.path)
        .field("state", changeStateName(change.state))
        .field("diskDelta", change.diskDelta)
        .field("logicalDelta", change.logicalDelta)
        .field("diskBefore", change.diskBefore)
        .field("diskAfter", change.diskAfter)
        .endObject();
}

}

void writeSummary(JsonWriter& json, const ScanResult& result) {
    const Totals totals = countTotals(result);
    json.beginObject()
        .field("root", result.root)
        .field("fileSystem", result.fileSystem)
        .field("scannedAt", formatTimestamp(result.scannedAt))
        .field("durationMs", result.durationMs)
        .field("diskSize", result.rootEntry().totalDisk)
        .field("logicalSize", result.rootEntry().totalLogical)
        .field("files", totals.files)
        .field("folders", totals.folders)
        .field("links", totals.links)
        .field("hardLinkRepeats", totals.hardLinkRepeats)
        .field("hardLinkRepeatBytes", totals.hardLinkRepeatBytes)
        .field("cloudOnlyFiles", totals.cloudOnlyFiles)
        .field("sparseFiles", totals.sparseFiles)
        .field("compressedFiles", totals.compressedFiles)
        .field("issues", result.issues.size())
        .endObject();
}

void writeFolders(JsonWriter& json, const ScanResult& result, SizeMeasure measure, std::size_t limit) {
    writeList(json, largestChildren(result, 0, measure), limit, [&](std::uint32_t index) {
        const Entry& entry = result.entries[index];
        const char* kind = entry.kind == EntryKind::directory ? "folder"
                           : entry.kind == EntryKind::link    ? "link"
                                                              : "file";
        json.beginObject()
            .field("name", result.name(index))
            .field("kind", kind)
            .field("diskSize", entry.totalDisk)
            .field("logicalSize", entry.totalLogical)
            .field("files", entry.fileCount)
            .endObject();
    });
}

void writeLargest(JsonWriter& json, const ScanResult& result, SizeMeasure measure, std::size_t limit) {
    writeList(json, largestFiles(result, measure, limit), limit, [&](std::uint32_t index) {
        const Entry& entry = result.entries[index];
        json.beginObject()
            .field("path", result.path(index))
            .field("diskSize", entry.diskSize)
            .field("logicalSize", entry.logicalSize)
            .field("modified", toUnixSeconds(entry.modified))
            .field("hardLinked", entry.has(flagHardLinked))
            .field("cloudOnly", entry.has(flagCloudOnly))
            .endObject();
    });
}

void writeTypes(JsonWriter& json, const ScanResult& result, SizeMeasure measure, std::size_t limit) {
    const TypeBreakdown breakdown = breakDownTypes(result, measure);
    json.beginObject().key("groups").beginArray();
    for (std::size_t index = 0; index < typeGroupCount; ++index) {
        const auto group = static_cast<TypeGroup>(index);
        json.beginObject().field("key", typeGroupKey(group)).field("label", typeGroupLabel(group));
        writeTally(json, breakdown.groups[index]);
        json.endObject();
    }
    json.endArray().key("extensions");
    writeList(json, breakdown.extensions, limit, [&](const ExtensionRow& row) {
        json.beginObject().field("extension", row.extension).field("group", typeGroupKey(row.group));
        writeTally(json, row.tally);
        json.endObject();
    });
    json.endObject();
}

void writeAges(JsonWriter& json, const ScanResult& result) {
    const auto bands = breakDownAges(result);
    json.beginArray();
    for (std::size_t index = 0; index < ageBandCount; ++index) {
        json.beginObject().field("key", ageBands[index].key).field("label", ageBands[index].label);
        writeTally(json, bands[index]);
        json.endObject();
    }
    json.endArray();
}

void writeIssues(JsonWriter& json, const std::vector<Issue>& issues, std::size_t limit) {
    writeList(json, issues, limit, [&](const Issue& issue) {
        json.beginObject()
            .field("path", issue.path)
            .field("kind", issueKindName(issue.kind))
            .field("label", issueKindLabel(issue.kind))
            .field("code", issue.code)
            .field("reason", issue.code == 0 ? std::string() : describeError(issue.code))
            .endObject();
    });
}

void writeDuplicates(JsonWriter& json, const ScanResult& result, const DuplicateReport& report, std::size_t limit) {
    json.beginObject()
        .field("minimumSize", report.minimumSize)
        .field("reclaimable", report.reclaimable)
        .field("sameSizeFiles", report.sameSizeFiles)
        .field("fullyHashedFiles", report.fullyHashedFiles)
        .field("bytesRead", report.bytesRead)
        .field("cloudFilesSkipped", report.cloudFilesSkipped)
        .key("groups");
    writeList(json, report.groups, limit, [&](const DuplicateGroup& group) {
        json.beginObject()
            .field("sha256", toHex(group.digest))
            .field("fileSize", group.fileSize)
            .field("reclaimable", group.reclaimable)
            .key("paths")
            .beginArray();
        for (const std::uint32_t index : group.entries) {
            json.value(result.path(index));
        }
        json.endArray().endObject();
    });
    json.key("issues");
    writeIssues(json, report.issues, limit);
    json.endObject();
}

void writeComparison(JsonWriter& json, const Comparison& comparison, std::size_t limit) {
    json.beginObject()
        .field("rootBefore", comparison.rootBefore)
        .field("rootAfter", comparison.rootAfter)
        .field("differentRoots", comparison.differentRoots)
        .field("scannedBefore", formatTimestamp(comparison.scannedBefore))
        .field("scannedAfter", formatTimestamp(comparison.scannedAfter))
        .field("diskBefore", comparison.diskBefore)
        .field("diskAfter", comparison.diskAfter)
        .field("diskDelta", comparison.diskDelta)
        .field("logicalDelta", comparison.logicalDelta)
        .field("fileDelta", comparison.fileDelta)
        .key("folders");
    const auto writeItem = [&](const Change& change) { writeChange(json, change); };
    writeList(json, comparison.folders, limit, writeItem);
    json.key("files");
    writeList(json, comparison.files, limit, writeItem);
    json.endObject();
}

}
