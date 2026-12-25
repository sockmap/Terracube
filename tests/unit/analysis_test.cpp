#include "analysis.hpp"
#include "sample_scan.hpp"

#include <doctest/doctest.h>

using namespace terracube;
using namespace terracube::test;

TEST_CASE("extensions are lower case and ignore names that only look like one") {
    CHECK(extensionOf(L"Photo.JPG") == L"jpg");
    CHECK(extensionOf(L"archive.tar.gz") == L"gz");
    CHECK(extensionOf(L".gitignore") == L"");
    CHECK(extensionOf(L"trailing.") == L"");
    CHECK(extensionOf(L"plain") == L"");
    CHECK(extensionOf(L"Notes v1. final copy") == L"");
    CHECK(extensionOf(L"x.abcdefghijklmnopq") == L"");
    CHECK(extensionOf(L"\u0416.\u0422\u0425\u0422") == L"\u0442\u0445\u0442");
}

TEST_CASE("known extensions belong to one group") {
    CHECK(typeGroupOf(L"mkv") == TypeGroup::video);
    CHECK(typeGroupOf(L"dll") == TypeGroup::programs);
    CHECK(typeGroupOf(L"cat") == TypeGroup::data);
    CHECK(typeGroupOf(L"") == TypeGroup::other);
    CHECK(typeGroupOf(L"zzz") == TypeGroup::other);
}

TEST_CASE("age bands have exact edges") {
    constexpr std::int64_t day = 864'000'000'000;
    const auto band = [](std::int64_t days) { return ageBandOf(sampleTime - days * day, sampleTime); };
    CHECK(band(0) == 0);
    CHECK(band(29) == 0);
    CHECK(band(30) == 1);
    CHECK(band(89) == 1);
    CHECK(band(90) == 2);
    CHECK(band(365) == 3);
    CHECK(band(730) == 4);
    CHECK(band(1826) == 5);
    CHECK(ageBandOf(0, sampleTime) == 6);
    CHECK(ageBandOf(sampleTime + day / 2, sampleTime) == 0);
    CHECK(ageBandOf(sampleTime + 2 * day, sampleTime) == 6);
}

TEST_CASE("breakdowns add up to the total and skip repeated hard links") {
    const ScanResult scan = sampleScan({
        {L"a.txt", 0, EntryKind::file, 100, flagHardLinked},
        {L"b.txt", 0, EntryKind::file, 100, flagHardLinked | flagHardLinkRepeat},
        {L"dir", 0, EntryKind::directory, 0},
        {L"link", 0, EntryKind::link, 0},
        {L"c.dll", 3, EntryKind::file, 900},
        {L"d.TXT", 3, EntryKind::file, 50},
    });
    CHECK(scan.rootEntry().totalDisk == 1050);
    CHECK(scan.rootEntry().fileCount == 4);
    CHECK(scan.rootEntry().directoryCount == 1);
    CHECK(scan.path(5) == L"C:\\sample\\dir\\c.dll");

    const TypeBreakdown types = breakDownTypes(scan, SizeMeasure::disk);
    REQUIRE(types.extensions.size() == 2);
    CHECK(types.extensions[0].extension == L"dll");
    CHECK(types.extensions[1].tally.diskSize == 150);
    CHECK(types.extensions[1].tally.files == 2);
    CHECK(breakDownAges(scan)[0].diskSize == 1050);

    CHECK(largestFiles(scan, SizeMeasure::disk, 2) == std::vector<std::uint32_t>{5, 1});
    CHECK(largestFiles(scan, SizeMeasure::disk, 99).size() == 3);
    CHECK(largestChildren(scan, 0, SizeMeasure::disk).front() == 3);

    const Totals totals = countTotals(scan);
    CHECK(totals.links == 1);
    CHECK(totals.hardLinkRepeats == 1);
    CHECK(totals.hardLinkRepeatBytes == 100);
}

TEST_CASE("absurd sizes saturate instead of wrapping") {
    const ScanResult scan = sampleScan({
        {L"a", 0, EntryKind::file, UINT64_MAX},
        {L"b", 0, EntryKind::file, UINT64_MAX},
    });
    CHECK(scan.rootEntry().totalLogical == UINT64_MAX);
}
