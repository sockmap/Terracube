#include "arguments.hpp"

#include "text.hpp"

#include <algorithm>
#include <array>
#include <functional>
#include <limits>
#include <string_view>

namespace terracube {

namespace {

enum CommandBit : unsigned {
    onScan = 1 << 0,
    onLargest = 1 << 1,
    onTypes = 1 << 2,
    onAges = 1 << 3,
    onDuplicates = 1 << 4,
    onIssues = 1 << 5,
    onCompare = 1 << 6,
    onReport = 1 << 7,
    onEvery = (1 << 8) - 1,
};

struct CommandDefinition {
    std::wstring_view name;
    Command command;
    unsigned bit;
    std::size_t pathCount;
};

constexpr std::array commandDefinitions{
    CommandDefinition{L"scan", Command::scan, onScan, 1},
    CommandDefinition{L"largest", Command::largest, onLargest, 1},
    CommandDefinition{L"types", Command::types, onTypes, 1},
    CommandDefinition{L"ages", Command::ages, onAges, 1},
    CommandDefinition{L"duplicates", Command::duplicates, onDuplicates, 1},
    CommandDefinition{L"issues", Command::issues, onIssues, 1},
    CommandDefinition{L"compare", Command::compare, onCompare, 2},
    CommandDefinition{L"report", Command::report, onReport, 1},
};

std::uint64_t parseWhole(std::wstring_view text, std::uint64_t highest, const std::string& subject) {
    std::uint64_t value = 0;
    const bool digitsOnly = !text.empty() && std::ranges::all_of(text, [](wchar_t c) { return c >= L'0' && c <= L'9'; });
    if (!digitsOnly) {
        throw UsageError(subject + " needs a whole number, not '" + toUtf8(text) + "'");
    }
    for (const wchar_t digit : text) {
        const std::uint64_t next = static_cast<std::uint64_t>(digit - L'0');
        if (value > (highest - next) / 10) {
            throw UsageError(subject + " is too large");
        }
        value = value * 10 + next;
    }
    return value;
}

SizeMeasure parseMeasure(const std::wstring& text) {
    if (text == L"disk") {
        return SizeMeasure::disk;
    }
    if (text == L"logical") {
        return SizeMeasure::logical;
    }
    throw UsageError("--by needs 'disk' or 'logical', not '" + toUtf8(text) + "'");
}

struct OptionDefinition {
    std::wstring_view name;
    unsigned commands;
    bool takesValue;
    std::function<void(Arguments&, const std::wstring&)> apply;
};

const std::vector<OptionDefinition>& optionDefinitions() {
    static const std::vector<OptionDefinition> options{
        {L"--json", onEvery & ~onReport, false, [](Arguments& a, const std::wstring&) { a.json = true; }},
        {L"--quiet", onEvery, false, [](Arguments& a, const std::wstring&) { a.quiet = true; }},
        {L"--strict", onEvery & ~onCompare, false, [](Arguments& a, const std::wstring&) { a.strict = true; }},
        {L"--exact", onEvery & ~onCompare, false, [](Arguments& a, const std::wstring&) { a.exactSizes = true; }},
        {L"--duplicates", onReport, false, [](Arguments& a, const std::wstring&) { a.withDuplicates = true; }},
        {L"--by", onScan | onLargest | onTypes, true,
         [](Arguments& a, const std::wstring& text) { a.measure = parseMeasure(text); }},
        {L"--top", onEvery & ~onReport & ~onAges, true,
         [](Arguments& a, const std::wstring& text) {
             const auto count = static_cast<std::size_t>(parseWhole(text, UINT32_MAX, "--top"));
             a.top = count == 0 ? std::numeric_limits<std::size_t>::max() : count;
         }},
        {L"--min-size", onDuplicates | onReport, true,
         [](Arguments& a, const std::wstring& text) { a.minimumSize = parseSize(text); }},
        {L"--threads", onEvery & ~onCompare, true,
         [](Arguments& a, const std::wstring& text) {
             a.threads = static_cast<unsigned>(parseWhole(text, 64, "--threads"));
             if (a.threads == 0) {
                 throw UsageError("--threads needs a number from 1 to 64");
             }
         }},
        {L"--max-entries", onReport, true,
         [](Arguments& a, const std::wstring& text) {
             a.treeEntries = static_cast<std::size_t>(parseWhole(text, 1'000'000, "--max-entries"));
             if (a.treeEntries == 0) {
                 throw UsageError("--max-entries needs a number from 1 to 1000000");
             }
         }},
        {L"--save", onScan, true, [](Arguments& a, const std::wstring& text) { a.savePath = text; }},
        {L"--out", onReport, true, [](Arguments& a, const std::wstring& text) { a.outputPath = text; }},
        {L"--baseline", onReport, true, [](Arguments& a, const std::wstring& text) { a.baselinePath = text; }},
    };
    return options;
}

const CommandDefinition& findCommand(const std::wstring& name) {
    const auto found = std::ranges::find(commandDefinitions, name, &CommandDefinition::name);
    if (found == commandDefinitions.end()) {
        throw UsageError("Unknown command '" + toUtf8(name) + "'");
    }
    return *found;
}

const OptionDefinition& findOption(const std::wstring& name, const CommandDefinition& command) {
    const auto& options = optionDefinitions();
    const auto found = std::ranges::find(options, name, &OptionDefinition::name);
    if (found == options.end()) {
        throw UsageError("Unknown option '" + toUtf8(name) + "'");
    }
    if ((found->commands & command.bit) == 0) {
        throw UsageError(toUtf8(name) + " does not apply to '" + toUtf8(command.name) + "'");
    }
    return *found;
}

void requireComplete(const Arguments& arguments, const CommandDefinition& command) {
    if (arguments.paths.size() != command.pathCount) {
        throw UsageError(command.pathCount == 1 ? "'" + toUtf8(command.name) + "' needs exactly one folder or saved scan"
                                                : "'compare' needs two saved scans: the older one, then the newer one");
    }
    if (arguments.command == Command::report && arguments.outputPath.empty()) {
        throw UsageError("'report' needs --out <file.html>");
    }
}

}

std::uint64_t parseSize(const std::wstring& text) {
    constexpr std::wstring_view suffixes = L"KMGT";
    std::wstring_view digits = text;
    std::uint64_t scale = 1;
    if (!digits.empty()) {
        const wchar_t last = digits.back() >= L'a' ? static_cast<wchar_t>(digits.back() - 32) : digits.back();
        const std::size_t suffix = suffixes.find(last);
        if (suffix != std::wstring_view::npos) {
            scale = 1ull << (10 * (suffix + 1));
            digits.remove_suffix(1);
        }
    }
    return parseWhole(digits, INT64_MAX / scale, "--min-size") * scale;
}

Arguments parseArguments(const std::vector<std::wstring>& words) {
    Arguments arguments;
    const auto asksFor = [&](std::initializer_list<std::wstring_view> names) {
        return words.size() == 1 && std::ranges::find(names, words.front()) != names.end();
    };
    if (words.empty() || asksFor({L"help", L"--help", L"-h", L"/?"})) {
        return arguments;
    }
    if (asksFor({L"version", L"--version"})) {
        arguments.command = Command::version;
        return arguments;
    }
    const CommandDefinition& command = findCommand(words.front());
    arguments.command = command.command;
    bool optionsEnded = false;
    for (std::size_t index = 1; index < words.size(); ++index) {
        const std::wstring& word = words[index];
        if (!optionsEnded && word == L"--") {
            optionsEnded = true;
        } else if (!optionsEnded && word == L"--help") {
            return Arguments{};
        } else if (!optionsEnded && word.starts_with(L"--")) {
            const OptionDefinition& option = findOption(word, command);
            if (option.takesValue && index + 1 == words.size()) {
                throw UsageError(toUtf8(word) + " needs a value");
            }
            option.apply(arguments, option.takesValue ? words[++index] : std::wstring());
        } else {
            arguments.paths.push_back(word);
        }
    }
    requireComplete(arguments, command);
    return arguments;
}

const char* usageText() {
    return R"(Terracube - see what your disk is made of

Usage
  terracube scan <source>              Totals and the largest items in the folder
  terracube largest <source>           Largest files
  terracube types <source>             Space by file type
  terracube ages <source>              Space by time since last change
  terracube duplicates <folder>        Files with identical content
  terracube issues <source>            Every place that could not be read
  terracube compare <older> <newer>    What grew between two saved scans
  terracube report <source> --out <file.html>
                                       Offline report with an interactive treemap

A <source> is a folder or a scan saved with 'scan --save'.

Options
  --json               Print JSON instead of a table (not for report)
  --top <n>            Rows to show, 0 for all (default 20)
  --by disk|logical    Rank by size on disk or by file size (scan, largest, types)
  --save <file>        Save the scan (scan)
  --min-size <size>    Ignore smaller files, for example 64K or 1M
                       (duplicates and report, default 4096)
  --duplicates         Include duplicates (report)
  --baseline <file>    Include growth since a saved scan (report)
  --max-entries <n>    Items kept in the treemap (report, default 20000)
  --exact              Open every file for its current size, slower
  --threads <n>        Scanning threads, 1 to 64
  --strict             Exit with 3 if anything could not be read
  --quiet              No progress on the terminal

Exit codes: 0 success, 1 failure, 2 wrong usage, 3 incomplete with --strict

Terracube only reads. It never changes, moves or deletes what it scans, and it
never overwrites an existing file with its own output.
)";
}

}
