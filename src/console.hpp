#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace terracube {

enum class Stream { output, error };

bool isTerminal(Stream stream);
void writeText(Stream stream, std::string_view text);

class Table {
public:
    explicit Table(std::vector<std::string> headings);
    void row(std::vector<std::string> cells);
    std::string render() const;

private:
    std::vector<std::vector<std::string>> rows_;
};

}
