#include "duplicates.hpp"
#include "scanner.hpp"
#include "temporary_tree.hpp"
#include "windows_api.hpp"

#include <doctest/doctest.h>

using namespace terracube;
using namespace terracube::test;

TEST_CASE("only files with identical content are grouped") {
    const TemporaryTree tree;
    std::string middleDiffers(200'000, 'a');
    middleDiffers[100'000] = 'b';
    std::string endDiffers(200'000, 'a');
    endDiffers.back() = 'b';
    tree.file(L"one", 200'000, 'a');
    tree.file(L"two", 200'000, 'a');
    tree.file(L"middle", middleDiffers);
    tree.file(L"end", endDiffers);
    tree.file(L"alone", 123'456, 'a');
    const ScanResult scan = scanFolder(tree.path());
    const DuplicateReport report = findDuplicates(scan);
    REQUIRE(report.groups.size() == 1);
    CHECK(report.groups[0].entries.size() == 2);
    CHECK(scan.name(report.groups[0].entries[0]) == L"one");
    CHECK(report.groups[0].fileSize == 200'000);
    CHECK(report.reclaimable == scan.entries[report.groups[0].entries[0]].diskSize);
    CHECK(report.sameSizeFiles == 4);
    CHECK(report.fullyHashedFiles == 3);
    CHECK(report.bytesRead == 4 * 32768 + 3 * 200'000);
}

TEST_CASE("small files, empty files and hard links are not duplicates") {
    const TemporaryTree tree;
    tree.file(L"empty1", "");
    tree.file(L"empty2", "");
    tree.file(L"small1", 100, 's');
    tree.file(L"small2", 100, 's');
    const std::wstring original = tree.file(L"linked1", 50'000, 'l');
    REQUIRE(CreateHardLinkW(tree.at(L"linked2").c_str(), original.c_str(), nullptr));
    const ScanResult scan = scanFolder(tree.path());
    CHECK(findDuplicates(scan).groups.empty());
    const DuplicateReport everything = findDuplicates(scan, {0, 2});
    REQUIRE(everything.groups.size() == 1);
    CHECK(everything.groups[0].fileSize == 100);
}

TEST_CASE("a file that cannot be opened is listed and left out") {
    const TemporaryTree tree;
    const std::wstring locked = tree.file(L"a", 10'000, 'x');
    tree.file(L"b", 10'000, 'x');
    tree.file(L"c", 10'000, 'x');
    const ScanResult scan = scanFolder(tree.path());
    const UniqueHandle lock(CreateFileW(locked.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr));
    REQUIRE(lock);
    const DuplicateReport report = findDuplicates(scan);
    REQUIRE(report.issues.size() == 1);
    CHECK(report.issues[0].kind == IssueKind::unreadableFile);
    CHECK(report.issues[0].code == ERROR_SHARING_VIOLATION);
    REQUIRE(report.groups.size() == 1);
    CHECK(report.groups[0].entries.size() == 2);
}

TEST_CASE("files replaced or resized after the scan are reported as changed") {
    const TemporaryTree tree;
    const std::wstring replaced = tree.file(L"a", 10'000, 'x');
    const std::wstring resized = tree.file(L"b", 10'000, 'x');
    tree.file(L"c", 10'000, 'x');
    const ScanResult scan = scanFolder(tree.path());
    const std::wstring substitute = tree.file(L"other", 10'000, 'x');
    REQUIRE(MoveFileExW(substitute.c_str(), replaced.c_str(), MOVEFILE_REPLACE_EXISTING));
    {
        const UniqueHandle file(CreateFileW(resized.c_str(), GENERIC_WRITE, 0, nullptr, TRUNCATE_EXISTING, 0, nullptr));
        REQUIRE(file);
    }
    const DuplicateReport report = findDuplicates(scan);
    CHECK(report.groups.empty());
    REQUIRE(report.issues.size() == 2);
    CHECK(report.issues[0].kind == IssueKind::changedFile);
    CHECK(report.issues[1].kind == IssueKind::changedFile);
}
