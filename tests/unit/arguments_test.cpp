#include "arguments.hpp"

#include <doctest/doctest.h>

#include <limits>

using namespace terracube;

TEST_CASE("no words and help words ask for help") {
    CHECK(parseArguments({}).command == Command::help);
    CHECK(parseArguments({L"--help"}).command == Command::help);
    CHECK(parseArguments({L"scan", L"--help"}).command == Command::help);
    CHECK(parseArguments({L"--version"}).command == Command::version);
}

TEST_CASE("options are read in any position") {
    const Arguments arguments = parseArguments({L"scan", L"--top", L"5", L"C:\\", L"--json", L"--by", L"logical"});
    CHECK(arguments.command == Command::scan);
    CHECK(arguments.paths == std::vector<std::wstring>{L"C:\\"});
    CHECK(arguments.top == 5);
    CHECK(arguments.json);
    CHECK(arguments.measure == SizeMeasure::logical);
}

TEST_CASE("zero rows means every row") {
    CHECK(parseArguments({L"scan", L"x", L"--top", L"0"}).top == std::numeric_limits<std::size_t>::max());
}

TEST_CASE("a double dash allows folders that look like options") {
    CHECK(parseArguments({L"scan", L"--", L"--json"}).paths == std::vector<std::wstring>{L"--json"});
}

TEST_CASE("sizes accept binary suffixes") {
    CHECK(parseSize(L"0") == 0);
    CHECK(parseSize(L"64k") == 65536);
    CHECK(parseSize(L"2M") == 2097152);
    CHECK(parseSize(L"1T") == 1099511627776);
    for (const wchar_t* bad : {L"", L"K", L"-1", L"1.5M", L"1KB", L"9999999999999T", L"99999999999999999999"}) {
        CHECK_THROWS_AS(parseSize(bad), UsageError);
    }
}

TEST_CASE("wrong usage is refused") {
    const std::vector<std::vector<std::wstring>> refused{
        {L"delete", L"x"},
        {L"scan"},
        {L"scan", L"a", L"b"},
        {L"scan", L"a", L"--nope"},
        {L"scan", L"a", L"--top"},
        {L"scan", L"a", L"--top", L"many"},
        {L"scan", L"a", L"--by", L"weight"},
        {L"scan", L"a", L"--threads", L"0"},
        {L"scan", L"a", L"--threads", L"65"},
        {L"scan", L"a", L"--out", L"b"},
        {L"compare", L"a"},
        {L"compare", L"a", L"b", L"--exact"},
        {L"report", L"a"},
        {L"report", L"a", L"--out", L"b", L"--json"},
        {L"report", L"a", L"--out", L"b", L"--max-entries", L"0"},
    };
    for (const auto& words : refused) {
        CHECK_THROWS_AS(parseArguments(words), UsageError);
    }
}
