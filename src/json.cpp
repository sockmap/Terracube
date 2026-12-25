#include "json.hpp"

#include "text.hpp"

#include <cstdio>

namespace terracube {

void JsonWriter::separate() {
    if (afterKey_) {
        afterKey_ = false;
        return;
    }
    if (!hasItems_.empty()) {
        if (hasItems_.back()) {
            output_ += ',';
        }
        hasItems_.back() = true;
    }
}

void JsonWriter::open(char bracket) {
    separate();
    output_ += bracket;
    hasItems_.push_back(false);
}

void JsonWriter::close(char bracket) {
    output_ += bracket;
    hasItems_.pop_back();
}

JsonWriter& JsonWriter::beginObject() {
    open('{');
    return *this;
}

JsonWriter& JsonWriter::endObject() {
    close('}');
    return *this;
}

JsonWriter& JsonWriter::beginArray() {
    open('[');
    return *this;
}

JsonWriter& JsonWriter::endArray() {
    close(']');
    return *this;
}

JsonWriter& JsonWriter::key(std::string_view name) {
    value(name);
    output_ += ':';
    afterKey_ = true;
    return *this;
}

JsonWriter& JsonWriter::value(bool flag) {
    separate();
    output_ += flag ? "true" : "false";
    return *this;
}

JsonWriter& JsonWriter::value(std::string_view text) {
    return value(fromUtf8(text));
}

JsonWriter& JsonWriter::value(std::wstring_view text) {
    separate();
    output_ += '"';
    for (std::size_t index = 0; index < text.size(); ++index) {
        const wchar_t unit = text[index];
        const bool high = unit >= 0xD800 && unit <= 0xDBFF;
        const bool paired = high && index + 1 < text.size() && text[index + 1] >= 0xDC00 && text[index + 1] <= 0xDFFF;
        if (paired) {
            output_ += toUtf8(text.substr(index, 2));
            ++index;
        } else if (unit == L'"' || unit == L'\\') {
            output_ += '\\';
            output_ += static_cast<char>(unit);
        } else if (unit < 0x20 || unit == L'<' || unit == L'>' || unit == L'&' || unit == 0x2028 || unit == 0x2029 ||
                   (unit >= 0xD800 && unit <= 0xDFFF)) {
            appendEscaped(unit);
        } else if (unit < 0x80) {
            output_ += static_cast<char>(unit);
        } else {
            output_ += toUtf8(text.substr(index, 1));
        }
    }
    output_ += '"';
    return *this;
}

void JsonWriter::appendEscaped(std::uint32_t unit) {
    char buffer[8];
    std::snprintf(buffer, sizeof(buffer), "\\u%04x", unit);
    output_ += buffer;
}

}
