#include "compare.hpp"
#include "sample_scan.hpp"

#include <doctest/doctest.h>

#include <numeric>
#include <random>

using namespace terracube;
using namespace terracube::test;

namespace {

std::int64_t sumOf(const std::vector<Change>& changes) {
    return std::accumulate(changes.begin(), changes.end(), std::int64_t{0},
                           [](std::int64_t sum, const Change& change) { return sum + change.diskDelta; });
}

ScanResult randomScan(std::mt19937& random) {
    std::vector<SampleEntry> items;
    std::vector<std::uint32_t> folders{0};
    for (std::size_t position = 0; position < folders.size(); ++position) {
        for (wchar_t letter = L'a'; letter <= L'h'; ++letter) {
            if (random() % 3 == 0) {
                continue;
            }
            const bool folder = random() % 4 == 0 && folders.size() < 40;
            items.push_back({std::wstring(1, letter), folders[position],
                             folder ? EntryKind::directory : EntryKind::file, folder ? 0 : random() % 5 * 1000});
            if (folder) {
                folders.push_back(static_cast<std::uint32_t>(items.size()));
            }
        }
    }
    return sampleScan(items);
}

}

TEST_CASE("a scan compared with itself has no changes") {
    const ScanResult scan = sampleScan({{L"a", 0, EntryKind::file, 5}});
    const Comparison comparison = compareScans(scan, scan);
    CHECK(comparison.folders.empty());
    CHECK(comparison.files.empty());
    CHECK(comparison.diskDelta == 0);
}

TEST_CASE("growth, new folders, removed files and replaced kinds are told apart") {
    const ScanResult before = sampleScan({
        {L"logs", 0, EntryKind::directory, 0},
        {L"old.bin", 0, EntryKind::file, 300},
        {L"swap", 0, EntryKind::file, 70},
        {L"app.log", 1, EntryKind::file, 100},
    });
    const ScanResult after = sampleScan({
        {L"logs", 0, EntryKind::directory, 0},
        {L"new", 0, EntryKind::directory, 0},
        {L"swap", 0, EntryKind::directory, 0},
        {L"app.log", 1, EntryKind::file, 1100},
        {L"x", 2, EntryKind::file, 5000},
        {L"y", 3, EntryKind::file, 10},
    });
    const Comparison comparison = compareScans(before, after);
    CHECK(comparison.diskDelta == 5640);
    CHECK(sumOf(comparison.folders) == comparison.diskDelta);
    REQUIRE(comparison.folders.size() == 4);
    CHECK(comparison.folders[0].path == L"C:\\sample\\new");
    CHECK(comparison.folders[0].state == ChangeState::added);
    CHECK(comparison.folders[1].path == L"C:\\sample\\logs");
    CHECK(comparison.folders[1].diskDelta == 1000);
    CHECK(comparison.folders[3].path == L"C:\\sample");
    CHECK(comparison.folders[3].diskDelta == -370);
    REQUIRE(comparison.files.size() == 3);
    CHECK(comparison.files[0].path == L"C:\\sample\\logs\\app.log");
    CHECK(comparison.files[2].state == ChangeState::removed);
}

TEST_CASE("folder changes always add up to the total change") {
    std::mt19937 random(20260101);
    for (int round = 0; round < 300; ++round) {
        const ScanResult before = randomScan(random);
        const ScanResult after = randomScan(random);
        const Comparison comparison = compareScans(before, after);
        REQUIRE(sumOf(comparison.folders) == comparison.diskDelta);
        REQUIRE(compareScans(after, before).diskDelta == -comparison.diskDelta);
    }
}

TEST_CASE("different roots are flagged but letter case is not") {
    const ScanResult one = sampleScan({}, L"C:\\Data");
    CHECK_FALSE(compareScans(one, sampleScan({}, L"c:\\data")).differentRoots);
    CHECK(compareScans(one, sampleScan({}, L"D:\\Data")).differentRoots);
}
