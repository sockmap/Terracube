#include "console.hpp"

#include "text.hpp"
#include "windows_api.hpp"

#include <algorithm>

namespace terracube {

namespace {

HANDLE handleOf(Stream stream) {
    return GetStdHandle(stream == Stream::output ? STD_OUTPUT_HANDLE : STD_ERROR_HANDLE);
}

void writeToTerminal(HANDLE handle, std::wstring_view text) {
    constexpr std::size_t largestPiece = 8192;
    while (!text.empty()) {
        std::size_t length = std::min(text.size(), largestPiece);
        const bool splitsPair = length < text.size() && text[length - 1] >= 0xD800 && text[length - 1] <= 0xDBFF;
        length -= splitsPair ? 1 : 0;
        DWORD written = 0;
        if (!WriteConsoleW(handle, text.data(), static_cast<DWORD>(length), &written, nullptr) || written == 0) {
            throw SystemError("Cannot write to the terminal", GetLastError());
        }
        text.remove_prefix(written);
    }
}

void writeToPipe(HANDLE handle, std::string_view text) {
    constexpr std::size_t largestPiece = 1 << 20;
    while (!text.empty()) {
        DWORD written = 0;
        const DWORD length = static_cast<DWORD>(std::min(text.size(), largestPiece));
        if (!WriteFile(handle, text.data(), length, &written, nullptr) || written == 0) {
            throw SystemError("Cannot write the output", GetLastError());
        }
        text.remove_prefix(written);
    }
}

}

bool isTerminal(Stream stream) {
    DWORD mode = 0;
    return GetConsoleMode(handleOf(stream), &mode) != FALSE;
}

void writeText(Stream stream, std::string_view text) {
    if (isTerminal(stream)) {
        writeToTerminal(handleOf(stream), fromUtf8(text));
    } else {
        writeToPipe(handleOf(stream), text);
    }
}

Table::Table(std::vector<std::string> headings) {
    rows_.push_back(std::move(headings));
}

void Table::row(std::vector<std::string> cells) {
    rows_.push_back(std::move(cells));
}

std::string Table::render() const {
    const std::size_t columns = rows_.front().size();
    std::vector<std::size_t> widths(columns, 0);
    for (const auto& cells : rows_) {
        for (std::size_t column = 0; column < columns; ++column) {
            widths[column] = std::max(widths[column], cells[column].size());
        }
    }
    std::string output;
    for (const auto& cells : rows_) {
        output += "  ";
        for (std::size_t column = 0; column + 1 < columns; ++column) {
            output.append(widths[column] - cells[column].size(), ' ');
            output += cells[column];
            output += "  ";
        }
        output += cells.back();
        output += '\n';
    }
    return output;
}

}
