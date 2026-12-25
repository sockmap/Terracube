#include "hash.hpp"

#include "windows_api.hpp"

#include <bcrypt.h>

#include <algorithm>

namespace terracube {

namespace {

void requireSuccess(NTSTATUS status) {
    if (status < 0) {
        throw std::runtime_error("SHA-256 failed with status " + std::to_string(status));
    }
}

}

Sha256::Sha256() {
    requireSuccess(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &handle_, nullptr, 0, nullptr, 0, 0));
}

Sha256::~Sha256() {
    BCryptDestroyHash(handle_);
}

void Sha256::update(std::span<const std::uint8_t> bytes) {
    constexpr std::size_t largestPiece = 1u << 30;
    while (!bytes.empty()) {
        const auto piece = bytes.first(std::min(bytes.size(), largestPiece));
        requireSuccess(BCryptHashData(handle_, const_cast<PUCHAR>(piece.data()), static_cast<ULONG>(piece.size()), 0));
        bytes = bytes.subspan(piece.size());
    }
}

Digest Sha256::finish() {
    Digest digest{};
    requireSuccess(BCryptFinishHash(handle_, digest.data(), static_cast<ULONG>(digest.size()), 0));
    return digest;
}

Digest sha256(std::span<const std::uint8_t> bytes) {
    Sha256 hash;
    hash.update(bytes);
    return hash.finish();
}

std::string toHex(const Digest& digest) {
    constexpr char digits[] = "0123456789abcdef";
    std::string text;
    text.reserve(digest.size() * 2);
    for (const std::uint8_t byte : digest) {
        text += digits[byte >> 4];
        text += digits[byte & 0x0F];
    }
    return text;
}

}
