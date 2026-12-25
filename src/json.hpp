#pragma once

#include <concepts>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace terracube {

class JsonWriter {
public:
    JsonWriter& beginObject();
    JsonWriter& endObject();
    JsonWriter& beginArray();
    JsonWriter& endArray();
    JsonWriter& key(std::string_view name);
    JsonWriter& value(std::string_view text);
    JsonWriter& value(const char* text) { return value(std::string_view(text)); }
    JsonWriter& value(const std::string& text) { return value(std::string_view(text)); }
    JsonWriter& value(std::wstring_view text);
    JsonWriter& value(const std::wstring& text) { return value(std::wstring_view(text)); }
    JsonWriter& value(const wchar_t* text) { return value(std::wstring_view(text)); }
    JsonWriter& value(bool flag);
    template <std::integral Number>
        requires(!std::same_as<Number, bool>)
    JsonWriter& value(Number number) {
        separate();
        output_ += std::to_string(number);
        return *this;
    }

    template <typename Value>
    JsonWriter& field(std::string_view name, const Value& content) {
        return key(name).value(content);
    }

    std::string finish() { return std::move(output_); }

private:
    void separate();
    void open(char bracket);
    void close(char bracket);
    void appendEscaped(std::uint32_t unit);

    std::string output_;
    std::vector<bool> hasItems_;
    bool afterKey_ = false;
};

}
