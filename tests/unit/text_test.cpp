#include "hash.hpp"
#include "json.hpp"
#include "text.hpp"
#include "windows_api.hpp"

#include <doctest/doctest.h>

using namespace terracube;

TEST_CASE("sizes use binary units and round without overflowing a unit") {
    CHECK(formatBytes(0) == "0 B");
    CHECK(formatBytes(1023) == "1023 B");
    CHECK(formatBytes(1024) == "1.0 KiB");
    CHECK(formatBytes(1536) == "1.5 KiB");
    CHECK(formatBytes(1024 * 1024 - 1) == "1.0 MiB");
    CHECK(formatBytes(UINT64_MAX) == "16.0 EiB");
}

TEST_CASE("signed sizes keep their sign at the extremes") {
    CHECK(formatSignedBytes(0) == "0 B");
    CHECK(formatSignedBytes(2048) == "+2.0 KiB");
    CHECK(formatSignedBytes(-2048) == "-2.0 KiB");
    CHECK(formatSignedBytes(INT64_MIN) == "-8.0 EiB");
}

TEST_CASE("counts are grouped by thousands") {
    CHECK(formatCount(0) == "0");
    CHECK(formatCount(999) == "999");
    CHECK(formatCount(1000) == "1,000");
    CHECK(formatCount(1234567) == "1,234,567");
}

TEST_CASE("unicode survives and broken surrogates are replaced") {
    CHECK(toUtf8(L"\u00e9\u6f22") == "\xC3\xA9\xE6\xBC\xA2");
    CHECK(toUtf8(L"\xD83D\xDE00") == "\xF0\x9F\x98\x80");
    CHECK(toUtf8(std::wstring(1, wchar_t{0xD83D})) == "\xEF\xBF\xBD");
    CHECK(fromUtf8(toUtf8(L"\u6f22 \xD83D\xDE00")) == L"\u6f22 \xD83D\xDE00");
}

TEST_CASE("terminal text cannot carry escape sequences or reorder a line") {
    CHECK(toTerminalText(L"a\x1b[31m") == "a\xEF\xBF\xBD[31m");
    CHECK(toTerminalText(L"a\u202Egpj.exe") == "a\xEF\xBF\xBDgpj.exe");
}

TEST_CASE("dates handle missing and extreme values") {
    CHECK(formatDate(0) == "unknown");
    CHECK(formatDate(-5) == "unknown");
    CHECK(formatDate(INT64_MAX) == "30828-09-14");
    CHECK(formatTimestamp(116'444'736'000'000'000) == "1970-01-01T00:00:00Z");
    CHECK(toUnixSeconds(116'444'736'000'000'000) == 0);
}

TEST_CASE("json text is escaped for files and for script elements") {
    JsonWriter json;
    json.beginObject()
        .field("a", L"q\"b\\s\n</script>")
        .field("lone", std::wstring(1, wchar_t{0xDC01}))
        .field("pair", L"\xD83D\xDE00")
        .field("yes", true)
        .field("n", -3)
        .key("list")
        .beginArray()
        .value(1u)
        .beginArray()
        .endArray()
        .endArray()
        .endObject();
    CHECK(json.finish() == "{\"a\":\"q\\\"b\\\\s\\u000a\\u003c/script\\u003e\",\"lone\":\"\\udc01\",\"pair\":\""
                           "\xF0\x9F\x98\x80\",\"yes\":true,\"n\":-3,\"list\":[1,[]]}");
}

TEST_CASE("sha-256 matches the published test vectors") {
    CHECK(toHex(sha256({})) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    const std::array<std::uint8_t, 3> abc{'a', 'b', 'c'};
    CHECK(toHex(sha256(abc)) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

TEST_CASE("paths gain and lose the extended prefix") {
    CHECK(extendedPath(L"C:\\a") == L"\\\\?\\C:\\a");
    CHECK(extendedPath(L"\\\\server\\share") == L"\\\\?\\UNC\\server\\share");
    CHECK(extendedPath(L"\\\\?\\C:\\a") == L"\\\\?\\C:\\a");
    CHECK(displayPath(L"\\\\?\\C:\\a") == L"C:\\a");
    CHECK(displayPath(L"\\\\?\\UNC\\server\\share") == L"\\\\server\\share");
    CHECK(displayPath(L"\\\\?\\Volume{0}\\a") == L"\\\\?\\Volume{0}\\a");
    CHECK(absolutePath(L"c:") == L"c:\\");
    CHECK_THROWS(absolutePath(L""));
}
