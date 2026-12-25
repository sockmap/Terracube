#include "report.hpp"
#include "sample_scan.hpp"

#include <doctest/doctest.h>

using namespace terracube;
using namespace terracube::test;

namespace {

ScanResult nestedScan() {
    return sampleScan({
        {L"big", 0, EntryKind::directory, 0},
        {L"small.txt", 0, EntryKind::file, 5},
        {L"tiny.txt", 0, EntryKind::file, 2},
        {L"</script><b>.bin", 1, EntryKind::file, 900},
        {L"y.bin", 1, EntryKind::file, 10},
    });
}

bool contains(const std::string& text, std::string_view part) {
    return text.find(part) != std::string::npos;
}

}

TEST_CASE("a small scan keeps its whole tree") {
    const ScanResult scan = nestedScan();
    const std::string data = buildReportData({scan}, {});
    CHECK(contains(data, "\"parents\":[0,0,0,0,1,1]"));
    CHECK(contains(data, "\"disk\":[917,910,5,2,900,10]"));
    CHECK(contains(data, "\"remainders\":[]"));
    CHECK_FALSE(contains(data, "\"duplicates\""));
    CHECK_FALSE(contains(data, "\"comparison\""));
}

TEST_CASE("a pruned tree keeps the largest items and sums up the rest") {
    const ScanResult scan = nestedScan();
    const std::string data = buildReportData({scan}, {.treeEntries = 3, .listLength = 200});
    CHECK(contains(data, "\"parents\":[0,0,1]"));
    CHECK(contains(data, "\"disk\":[917,910,900]"));
    CHECK(contains(data, "\"remainders\":[[0,2,7,7],[1,1,10,10]]"));
    CHECK(contains(data, "\"totalEntries\":6"));
}

TEST_CASE("names cannot close the script element that carries them") {
    const ScanResult scan = nestedScan();
    const std::string data = buildReportData({scan}, {});
    CHECK_FALSE(contains(data, "</script"));
    const std::string page = fillTemplate("<script id=\"terracube-data\" type=\"application/json\">null</script>", data);
    CHECK(page == "<script id=\"terracube-data\" type=\"application/json\">" + data + "</script>");
}

TEST_CASE("a template without a data slot is refused") {
    CHECK_THROWS(fillTemplate("<html></html>", "{}"));
}
