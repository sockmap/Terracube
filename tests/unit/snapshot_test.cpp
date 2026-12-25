#include "hash.hpp"
#include "sample_scan.hpp"
#include "snapshot.hpp"

#include <doctest/doctest.h>

#include <random>

using namespace terracube;
using namespace terracube::test;

namespace {

ScanResult richScan() {
    ScanResult scan = sampleScan({
        {L"a", 0, EntryKind::directory, 0},
        {L"b \u6f22 \xD83D\xDE00", 0, EntryKind::file, UINT64_MAX / 4},
        {std::wstring(1, wchar_t{0xD800}), 0, EntryKind::link, 0},
        {L"c", 1, EntryKind::file, 7, flagHardLinked | flagHardLinkRepeat},
        {L"d", 1, EntryKind::directory, 0, flagUnreadable},
    });
    scan.issues.push_back({IssueKind::unreadableFolder, 5, L"C:\\sample\\a\\d"});
    return scan;
}

std::vector<std::uint8_t> resealed(std::vector<std::uint8_t> bytes) {
    bytes.resize(bytes.size() - 32);
    const Digest digest = sha256(bytes);
    bytes.insert(bytes.end(), digest.begin(), digest.end());
    return bytes;
}

}

TEST_CASE("a saved scan loads back unchanged") {
    const ScanResult scan = richScan();
    const auto bytes = encodeSnapshot(scan);
    const ScanResult loaded = decodeSnapshot(bytes);
    REQUIRE(loaded.entries.size() == scan.entries.size());
    for (std::size_t index = 0; index < scan.entries.size(); ++index) {
        CHECK(loaded.path(index) == scan.path(index));
        CHECK(loaded.entries[index].flags == scan.entries[index].flags);
        CHECK(loaded.entries[index].totalDisk == scan.entries[index].totalDisk);
        CHECK(loaded.entries[index].modified == scan.entries[index].modified);
    }
    REQUIRE(loaded.issues.size() == 1);
    CHECK(loaded.issues[0].code == 5);
    CHECK(encodeSnapshot(loaded) == bytes);
}

TEST_CASE("every shortened file is refused") {
    const auto bytes = encodeSnapshot(richScan());
    for (std::size_t length = 0; length < bytes.size(); ++length) {
        REQUIRE_THROWS_AS(decodeSnapshot(std::span(bytes).first(length)), SnapshotError);
    }
}

TEST_CASE("every single flipped bit is noticed") {
    const auto bytes = encodeSnapshot(richScan());
    for (std::size_t bit = 0; bit < bytes.size() * 8; ++bit) {
        auto damaged = bytes;
        damaged[bit / 8] ^= static_cast<std::uint8_t>(1u << (bit % 8));
        REQUIRE_THROWS_AS(decodeSnapshot(damaged), SnapshotError);
    }
}

TEST_CASE("hostile content with a valid checksum never breaks the loader") {
    const auto bytes = encodeSnapshot(richScan());
    std::mt19937 random(7);
    int accepted = 0;
    int refused = 0;
    for (int round = 0; round < 40000; ++round) {
        auto hostile = bytes;
        const int changes = 1 + static_cast<int>(random() % 4);
        for (int change = 0; change < changes; ++change) {
            hostile[8 + random() % (hostile.size() - 40)] = static_cast<std::uint8_t>(random());
        }
        try {
            const ScanResult loaded = decodeSnapshot(resealed(hostile));
            for (std::size_t index = 1; index < loaded.entries.size(); ++index) {
                REQUIRE(loaded.entries[index].parent < index);
            }
            ++accepted;
        } catch (const SnapshotError&) {
            ++refused;
        }
    }
    CHECK(accepted > 0);
    CHECK(refused > 0);
}
