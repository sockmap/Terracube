#include "scanner.hpp"
#include "temporary_tree.hpp"
#include "windows_api.hpp"

#include <doctest/doctest.h>

#include <algorithm>

using namespace terracube;
using namespace terracube::test;

namespace {

std::size_t indexOf(const ScanResult& scan, const std::wstring& path) {
    for (std::size_t index = 0; index < scan.entries.size(); ++index) {
        if (scan.path(index) == path) {
            return index;
        }
    }
    FAIL("entry not found");
    return 0;
}

}

TEST_CASE("an empty folder is a valid scan") {
    const TemporaryTree tree;
    const ScanResult scan = scanFolder(tree.path());
    CHECK(scan.entries.size() == 1);
    CHECK(scan.root == tree.path());
    CHECK(scan.issues.empty());
}

TEST_CASE("a missing folder and a file are refused") {
    const TemporaryTree tree;
    const std::wstring file = tree.file(L"a.txt", "x");
    CHECK_THROWS_AS(scanFolder(tree.at(L"missing")), SystemError);
    CHECK_THROWS_AS(scanFolder(file), std::invalid_argument);
}

TEST_CASE("the result does not depend on the number of threads") {
    const TemporaryTree tree;
    for (int folder = 0; folder < 30; ++folder) {
        const std::wstring name = L"f" + std::to_wstring(folder % 5) + L"\\g" + std::to_wstring(folder);
        tree.folder(name);
        for (int file = 0; file < 10; ++file) {
            tree.file(name + L"\\" + std::to_wstring(file), static_cast<std::size_t>(folder * 97 + file), 'x');
        }
    }
    const ScanResult one = scanFolder(tree.path(), {.threads = 1});
    const ScanResult many = scanFolder(tree.path(), {.threads = 16});
    REQUIRE(one.entries.size() == many.entries.size());
    CHECK(one.names == many.names);
    CHECK(one.rootEntry().totalLogical == many.rootEntry().totalLogical);
    CHECK(one.rootEntry().totalLogical == 10ull * 97 * (29 * 30 / 2) + 30 * 45);
}

TEST_CASE("a hard linked file is counted once with its current size") {
    const TemporaryTree tree;
    tree.folder(L"deep");
    const std::wstring original = tree.file(L"deep\\original.bin", 10'000, 'a');
    const std::wstring link = tree.at(L"another.bin");
    REQUIRE(CreateHardLinkW(link.c_str(), original.c_str(), nullptr));
    {
        const UniqueHandle file(CreateFileW(original.c_str(), FILE_APPEND_DATA, 0, nullptr, OPEN_EXISTING, 0, nullptr));
        REQUIRE(file);
        const std::string more(90'000, 'b');
        DWORD written = 0;
        REQUIRE(WriteFile(file.get(), more.data(), static_cast<DWORD>(more.size()), &written, nullptr));
    }
    const ScanResult scan = scanFolder(tree.path());
    CHECK(scan.rootEntry().totalLogical == 100'000);
    CHECK(scan.rootEntry().fileCount == 2);
    const Entry& counted = scan.entries[indexOf(scan, link)];
    const Entry& repeated = scan.entries[indexOf(scan, original)];
    CHECK_FALSE(counted.has(flagHardLinkRepeat));
    CHECK(repeated.has(flagHardLinkRepeat));
    CHECK(repeated.totalDisk == 0);
}

TEST_CASE("folders far beyond the classic path limit are scanned") {
    const TemporaryTree tree;
    std::wstring relative;
    for (int depth = 0; depth < 120; ++depth) {
        relative += (depth == 0 ? L"" : L"\\") + std::wstring(200, static_cast<wchar_t>(L'a' + depth % 26));
    }
    tree.folder(relative);
    tree.file(relative + L"\\bottom.txt", 12345, 'x');
    const ScanResult scan = scanFolder(tree.path());
    CHECK(scan.issues.empty());
    CHECK(scan.rootEntry().directoryCount == 120);
    CHECK(scan.rootEntry().totalLogical == 12345);
}

TEST_CASE("progress can be observed without changing the result") {
    const TemporaryTree tree;
    tree.file(L"a", 10, 'x');
    ScanOptions options;
    options.onProgress = [](const ScanProgress&) {};
    CHECK(scanFolder(tree.path(), options).rootEntry().totalLogical == 10);
}
