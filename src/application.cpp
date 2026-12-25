#include "application.hpp"

#include "analysis.hpp"
#include "arguments.hpp"
#include "compare.hpp"
#include "console.hpp"
#include "duplicates.hpp"
#include "json_sections.hpp"
#include "output_file.hpp"
#include "report.hpp"
#include "scanner.hpp"
#include "snapshot.hpp"
#include "text.hpp"
#include "windows_api.hpp"

#include <algorithm>
#include <new>
#include <optional>

namespace terracube {

namespace {

constexpr int exitSuccess = 0;
constexpr int exitFailure = 1;
constexpr int exitUsage = 2;
constexpr int exitIncomplete = 3;

struct Source {
    ScanResult scan;
    bool live = false;
};

bool isFolder(const std::wstring& path) {
    const DWORD attributes = GetFileAttributesW(extendedPath(absolutePath(path)).c_str());
    return attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

ScanResult loadSnapshot(const std::wstring& path) {
    try {
        return decodeSnapshot(readWholeFile(path));
    } catch (const SnapshotError& error) {
        throw SnapshotError(toTerminalText(path) + ": " + error.what());
    }
}

ScanResult scanWithProgress(const std::wstring& folder, const Arguments& arguments) {
    ScanOptions options;
    options.threads = arguments.threads;
    options.exactSizes = arguments.exactSizes;
    const bool showProgress = !arguments.quiet && isTerminal(Stream::error);
    bool shown = false;
    if (showProgress) {
        options.onProgress = [&shown](const ScanProgress& progress) {
            shown = true;
            writeText(Stream::error, "\r  Scanning  " + formatCount(progress.files) + " files in " +
                                         formatCount(progress.folders) + " folders");
        };
    }
    ScanResult scan = scanFolder(folder, options);
    if (shown) {
        writeText(Stream::error, "\r" + std::string(76, ' ') + "\r");
    }
    return scan;
}

Source openSource(const Arguments& arguments) {
    const std::wstring& path = arguments.paths.front();
    if (isFolder(path)) {
        return {scanWithProgress(path, arguments), true};
    }
    return {loadSnapshot(path), false};
}

void requireLiveSource(const Source& source, const std::string& feature) {
    if (!source.live) {
        throw std::invalid_argument(feature + " needs a folder, because a saved scan does not hold file contents");
    }
}

std::string sizePair(std::uint64_t disk, std::uint64_t logical) {
    return formatBytes(disk) + " on disk, " + formatBytes(logical) + " in files";
}

std::string percent(std::uint64_t part, std::uint64_t whole) {
    if (whole == 0) {
        return "0.0%";
    }
    const double tenths = static_cast<double>(part) * 1000.0 / static_cast<double>(whole);
    const auto rounded = static_cast<std::uint64_t>(tenths + 0.5);
    return std::to_string(rounded / 10) + "." + std::to_string(rounded % 10) + "%";
}

std::string moreRows(std::size_t shown, std::size_t total) {
    return total > shown ? "  ... " + formatCount(total - shown) + " more, use --top 0 to see all\n" : "";
}

std::string issueNotice(const ScanResult& scan) {
    if (scan.issues.empty()) {
        return "  Every folder was read.\n";
    }
    return "  " + formatCount(scan.issues.size()) +
           (scan.issues.size() == 1 ? " place" : " places") + " could not be read. Sizes are too low by what they hold.\n" +
           "  See them with: terracube issues <source>\n";
}

std::string itemName(const ScanResult& scan, std::uint32_t index) {
    const Entry& entry = scan.entries[index];
    std::string name = toTerminalText(scan.name(index));
    if (entry.kind == EntryKind::directory) {
        name += '\\';
    } else if (entry.kind == EntryKind::link) {
        name += "  (link, not followed)";
    } else if (entry.has(flagHardLinkRepeat)) {
        name += "  (hard link, counted once elsewhere)";
    }
    return name;
}

std::string renderScan(const ScanResult& scan, const Arguments& arguments) {
    const Totals totals = countTotals(scan);
    const Entry& root = scan.rootEntry();
    std::string text = "\n  " + toTerminalText(scan.root) + "\n  " + sizePair(root.totalDisk, root.totalLogical) + "\n  " +
                       formatCount(totals.files) + " files, " + formatCount(totals.folders) + " folders, " +
                       std::to_string(scan.durationMs) + " ms\n";
    if (totals.hardLinkRepeats > 0) {
        text += "  " + formatCount(totals.hardLinkRepeats) + " extra hard links not counted again (" +
                formatBytes(totals.hardLinkRepeatBytes) + ")\n";
    }
    if (totals.links > 0) {
        text += "  " + formatCount(totals.links) + " links and junctions not followed\n";
    }
    if (totals.cloudOnlyFiles > 0) {
        text += "  " + formatCount(totals.cloudOnlyFiles) + " cloud files not downloaded\n";
    }
    text += issueNotice(scan) + "\n";
    const auto children = largestChildren(scan, 0, arguments.measure);
    const std::size_t shown = std::min(children.size(), arguments.top);
    Table table({"On disk", "Share", "File size", "Files", "Name"});
    for (std::size_t position = 0; position < shown; ++position) {
        const Entry& entry = scan.entries[children[position]];
        table.row({formatBytes(entry.totalDisk),
                   percent(measuredSize(entry, arguments.measure), measuredSize(root, arguments.measure)),
                   formatBytes(entry.totalLogical), formatCount(entry.fileCount), itemName(scan, children[position])});
    }
    return text + table.render() + moreRows(shown, children.size());
}

std::string renderLargest(const ScanResult& scan, const Arguments& arguments) {
    const auto files = largestFiles(scan, arguments.measure, arguments.top);
    Table table({"On disk", "File size", "Changed", "Path"});
    for (const std::uint32_t index : files) {
        const Entry& entry = scan.entries[index];
        table.row({formatBytes(entry.diskSize), formatBytes(entry.logicalSize), formatDate(entry.modified),
                   toTerminalText(scan.path(index))});
    }
    return table.render();
}

std::string renderTypes(const ScanResult& scan, const Arguments& arguments) {
    const TypeBreakdown breakdown = breakDownTypes(scan, arguments.measure);
    const std::size_t shown = std::min(breakdown.extensions.size(), arguments.top);
    Table table({"On disk", "Share", "File size", "Files", "Type"});
    for (std::size_t index = 0; index < shown; ++index) {
        const ExtensionRow& row = breakdown.extensions[index];
        const bool byDisk = arguments.measure == SizeMeasure::disk;
        const std::string extension = row.extension.empty() ? "no extension" : "." + toTerminalText(row.extension);
        table.row({formatBytes(row.tally.diskSize),
                   byDisk ? percent(row.tally.diskSize, scan.rootEntry().totalDisk)
                          : percent(row.tally.logicalSize, scan.rootEntry().totalLogical),
                   formatBytes(row.tally.logicalSize), formatCount(row.tally.files),
                   extension + "  (" + typeGroupLabel(row.group) + ")"});
    }
    return table.render() + moreRows(shown, breakdown.extensions.size());
}

std::string renderAges(const ScanResult& scan) {
    const auto bands = breakDownAges(scan);
    Table table({"On disk", "Share", "File size", "Files", "Last changed"});
    for (std::size_t index = 0; index < ageBandCount; ++index) {
        table.row({formatBytes(bands[index].diskSize), percent(bands[index].diskSize, scan.rootEntry().totalDisk),
                   formatBytes(bands[index].logicalSize), formatCount(bands[index].files), ageBands[index].label});
    }
    return table.render();
}

std::string renderIssues(const std::vector<Issue>& issues, std::size_t top) {
    if (issues.empty()) {
        return "  Nothing was unreadable.\n";
    }
    std::string text;
    const std::size_t shown = std::min(issues.size(), top);
    for (std::size_t index = 0; index < shown; ++index) {
        const Issue& issue = issues[index];
        text += "  " + toTerminalText(issue.path) + "\n    " + issueKindLabel(issue.kind);
        text += issue.code == 0 ? "\n" : ": " + describeError(issue.code) + "\n";
    }
    return text + moreRows(shown, issues.size());
}

std::string renderDuplicates(const ScanResult& scan, const DuplicateReport& report, std::size_t top) {
    std::string text = "\n  " + formatCount(report.groups.size()) +
                       (report.groups.size() == 1 ? " set" : " sets") + " of identical files, " +
                       formatBytes(report.reclaimable) + " in extra copies\n  " + formatCount(report.sameSizeFiles) +
                       " files shared a size, " + formatBytes(report.bytesRead) + " read to compare them\n";
    if (report.cloudFilesSkipped > 0) {
        text += "  " + formatCount(report.cloudFilesSkipped) + " cloud files skipped, they were not downloaded\n";
    }
    const std::size_t shown = std::min(report.groups.size(), top);
    for (std::size_t index = 0; index < shown; ++index) {
        const DuplicateGroup& group = report.groups[index];
        text += "\n  " + std::to_string(group.entries.size()) + " x " + formatBytes(group.fileSize) + ", " +
                formatBytes(group.reclaimable) + " in extra copies\n";
        for (const std::uint32_t entry : group.entries) {
            text += "    " + toTerminalText(scan.path(entry)) + "\n";
        }
    }
    text += moreRows(shown, report.groups.size());
    if (!report.issues.empty()) {
        text += "\n  Files left out of the comparison\n" + renderIssues(report.issues, top);
    }
    return text;
}

std::string renderChanges(const std::string& title, const std::vector<Change>& changes, std::size_t top) {
    if (changes.empty()) {
        return "";
    }
    const std::size_t shown = std::min(changes.size(), top);
    Table table({"Change", "Before", "After", title});
    for (std::size_t index = 0; index < shown; ++index) {
        const Change& change = changes[index];
        const std::string state =
            change.state == ChangeState::changed ? "" : std::string("  (") + changeStateName(change.state) + ")";
        table.row({formatSignedBytes(change.diskDelta), formatBytes(change.diskBefore), formatBytes(change.diskAfter),
                   toTerminalText(change.path) + state});
    }
    return "\n" + table.render() + moreRows(shown, changes.size());
}

std::string renderComparison(const Comparison& comparison, std::size_t top) {
    std::string text = "\n  " + toTerminalText(comparison.rootAfter) + "\n  " + formatDate(comparison.scannedBefore) +
                       " to " + formatDate(comparison.scannedAfter) + ": " + formatSignedBytes(comparison.diskDelta) +
                       " on disk, from " + formatBytes(comparison.diskBefore) + " to " +
                       formatBytes(comparison.diskAfter) + "\n";
    if (comparison.differentRoots) {
        text += "  These scans are of different folders. The older one is " + toTerminalText(comparison.rootBefore) + "\n";
    }
    if (comparison.scannedBefore > comparison.scannedAfter) {
        text += "  The first scan is newer than the second, so growth is shown backwards.\n";
    }
    if (comparison.folders.empty()) {
        return text + "  No sizes changed.\n";
    }
    return text + renderChanges("Folder, by files directly inside", comparison.folders, top) +
           renderChanges("File", comparison.files, top);
}

template <typename Write>
std::string document(const char* name, Write write) {
    JsonWriter json;
    json.beginObject().field("schema", std::string("terracube/") + name + "/1");
    write(json);
    json.endObject();
    return json.finish() + "\n";
}

template <typename Write>
std::string sourceDocument(const char* name, const ScanResult& scan, Write write) {
    return document(name, [&](JsonWriter& json) {
        json.key("summary");
        writeSummary(json, scan);
        json.key(name);
        write(json);
    });
}

int exitCodeFor(const Arguments& arguments, const ScanResult& scan, const DuplicateReport* duplicates = nullptr) {
    const bool incomplete = !scan.issues.empty() || (duplicates != nullptr && !duplicates->issues.empty());
    return arguments.strict && incomplete ? exitIncomplete : exitSuccess;
}

DuplicateReport searchDuplicates(const ScanResult& scan, const Arguments& arguments) {
    return findDuplicates(scan, {arguments.minimumSize, arguments.threads});
}

int runScan(const Arguments& arguments) {
    if (!arguments.savePath.empty()) {
        requireNewFile(arguments.savePath);
    }
    const Source source = openSource(arguments);
    if (!arguments.savePath.empty()) {
        requireLiveSource(source, "--save");
        writeNewFile(arguments.savePath, encodeSnapshot(source.scan));
    }
    writeText(Stream::output, arguments.json ? sourceDocument("contents", source.scan,
                                                              [&](JsonWriter& json) {
                                                                  writeFolders(json, source.scan, arguments.measure,
                                                                               arguments.top);
                                                              })
                                             : renderScan(source.scan, arguments));
    return exitCodeFor(arguments, source.scan);
}

int runListing(const Arguments& arguments) {
    const ScanResult scan = openSource(arguments).scan;
    std::string text;
    if (arguments.command == Command::largest) {
        text = arguments.json ? sourceDocument("largest", scan,
                                               [&](JsonWriter& json) {
                                                   writeLargest(json, scan, arguments.measure, arguments.top);
                                               })
                              : renderLargest(scan, arguments);
    } else if (arguments.command == Command::types) {
        text = arguments.json ? sourceDocument("types", scan,
                                               [&](JsonWriter& json) {
                                                   writeTypes(json, scan, arguments.measure, arguments.top);
                                               })
                              : renderTypes(scan, arguments);
    } else if (arguments.command == Command::ages) {
        text = arguments.json ? sourceDocument("ages", scan, [&](JsonWriter& json) { writeAges(json, scan); })
                              : renderAges(scan);
    } else {
        text = arguments.json
                   ? sourceDocument("issues", scan,
                                    [&](JsonWriter& json) { writeIssues(json, scan.issues, arguments.top); })
                   : renderIssues(scan.issues, arguments.top);
    }
    writeText(Stream::output, text);
    return exitCodeFor(arguments, scan);
}

int runDuplicates(const Arguments& arguments) {
    const Source source = openSource(arguments);
    requireLiveSource(source, "Finding duplicates");
    const DuplicateReport report = searchDuplicates(source.scan, arguments);
    writeText(Stream::output, arguments.json ? sourceDocument("duplicates", source.scan,
                                                              [&](JsonWriter& json) {
                                                                  writeDuplicates(json, source.scan, report,
                                                                                  arguments.top);
                                                              })
                                             : renderDuplicates(source.scan, report, arguments.top));
    return exitCodeFor(arguments, source.scan, &report);
}

int runCompare(const Arguments& arguments) {
    const ScanResult before = loadSnapshot(arguments.paths[0]);
    const ScanResult after = loadSnapshot(arguments.paths[1]);
    const Comparison comparison = compareScans(before, after);
    writeText(Stream::output, arguments.json ? document("comparison",
                                                        [&](JsonWriter& json) {
                                                            json.key("comparison");
                                                            writeComparison(json, comparison, arguments.top);
                                                        })
                                             : renderComparison(comparison, arguments.top));
    return exitSuccess;
}

int runReport(const Arguments& arguments) {
    requireNewFile(arguments.outputPath);
    std::optional<ScanResult> baseline;
    if (!arguments.baselinePath.empty()) {
        baseline = loadSnapshot(arguments.baselinePath);
    }
    const Source source = openSource(arguments);
    std::optional<DuplicateReport> duplicates;
    if (arguments.withDuplicates) {
        requireLiveSource(source, "--duplicates");
        duplicates = searchDuplicates(source.scan, arguments);
    }
    std::optional<Comparison> comparison;
    if (baseline) {
        comparison = compareScans(*baseline, source.scan);
    }
    ReportOptions options;
    options.treeEntries = arguments.treeEntries;
    const ReportContent content{source.scan, duplicates ? &*duplicates : nullptr, comparison ? &*comparison : nullptr};
    const std::string page = fillTemplate(embeddedTemplate(), buildReportData(content, options));
    writeNewFile(arguments.outputPath, page);
    if (!arguments.quiet) {
        writeText(Stream::output, "  Report written to " + toTerminalText(displayPath(absolutePath(arguments.outputPath))) +
                                      " (" + formatBytes(page.size()) + ")\n");
    }
    return exitCodeFor(arguments, source.scan, content.duplicates);
}

int dispatch(const Arguments& arguments) {
    switch (arguments.command) {
    case Command::help: writeText(Stream::output, usageText()); return exitSuccess;
    case Command::version: writeText(Stream::output, "terracube " TERRACUBE_VERSION "\n"); return exitSuccess;
    case Command::scan: return runScan(arguments);
    case Command::largest:
    case Command::types:
    case Command::ages:
    case Command::issues: return runListing(arguments);
    case Command::duplicates: return runDuplicates(arguments);
    case Command::compare: return runCompare(arguments);
    case Command::report: return runReport(arguments);
    }
    return exitUsage;
}

int fail(int code, const std::string& message) noexcept {
    try {
        writeText(Stream::error, "terracube: " + message + "\n");
    } catch (...) {
        return code;
    }
    return code;
}

}

int runApplication(const std::vector<std::wstring>& words) {
    try {
        return dispatch(parseArguments(words));
    } catch (const UsageError& error) {
        return fail(exitUsage, std::string(error.what()) + ". Run 'terracube help' for usage");
    } catch (const std::bad_alloc&) {
        return fail(exitFailure, "Not enough memory");
    } catch (const std::exception& error) {
        return fail(exitFailure, error.what());
    }
}

}
