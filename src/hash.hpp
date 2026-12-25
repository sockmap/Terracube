#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace terracube {

using Digest = std::array<std::uint8_t, 32>;

class Sha256 {
public:
    Sha256();
    ~Sha256();
    Sha256(const Sha256&) = delete;
    Sha256& operator=(const Sha256&) = delete;

    void update(std::span<const std::uint8_t> bytes);
    Digest finish();

private:
    void* handle_ = nullptr;
};

Digest sha256(std::span<const std::uint8_t> bytes);
std::string toHex(const Digest& digest);

}
