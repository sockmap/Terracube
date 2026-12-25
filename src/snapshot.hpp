#pragma once

#include "model.hpp"

#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

namespace terracube {

class SnapshotError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

std::vector<std::uint8_t> encodeSnapshot(const ScanResult& result);
ScanResult decodeSnapshot(std::span<const std::uint8_t> bytes);
bool looksLikeSnapshot(std::span<const std::uint8_t> bytes);

}
