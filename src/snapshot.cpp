#include "snapshot.hpp"

#include "hash.hpp"

#include <algorithm>
#include <array>
#include <string_view>

namespace terracube {

namespace {

constexpr std::array<std::uint8_t, 8> magic{'T', 'C', 'U', 'B', 'E', 1, '\r', '\n'};
constexpr std::size_t smallestEntry = 7;
constexpr std::size_t digestSize = Digest{}.size();

class Encoder {
public:
    void raw(std::span<const std::uint8_t> bytes) { bytes_.insert(bytes_.end(), bytes.begin(), bytes.end()); }

    void number(std::uint64_t value) {
        while (value >= 0x80) {
            bytes_.push_back(static_cast<std::uint8_t>(value) | 0x80);
            value >>= 7;
        }
        bytes_.push_back(static_cast<std::uint8_t>(value));
    }

    void text(std::wstring_view value) {
        number(value.size());
        for (const wchar_t unit : value) {
            number(unit);
        }
    }

    std::vector<std::uint8_t> finish() {
        raw(sha256(bytes_));
        return std::move(bytes_);
    }

private:
    std::vector<std::uint8_t> bytes_;
};

class Decoder {
public:
    explicit Decoder(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}

    std::uint64_t number() {
        std::uint64_t value = 0;
        for (unsigned shift = 0; shift < 64; shift += 7) {
            if (position_ >= bytes_.size()) {
                throw SnapshotError("The saved scan ends too early");
            }
            const std::uint8_t byte = bytes_[position_++];
            if (shift == 63 && byte > 1) {
                break;
            }
            value |= static_cast<std::uint64_t>(byte & 0x7F) << shift;
            if ((byte & 0x80) == 0) {
                return value;
            }
        }
        throw SnapshotError("The saved scan contains an invalid number");
    }

    std::uint64_t numberUpTo(std::uint64_t highest) {
        const std::uint64_t value = number();
        if (value > highest) {
            throw SnapshotError("The saved scan contains a value out of range");
        }
        return value;
    }

    std::int64_t time() { return static_cast<std::int64_t>(numberUpTo(INT64_MAX)); }

    void text(std::wstring& output) {
        const std::uint64_t length = numberUpTo(remaining());
        for (std::uint64_t index = 0; index < length; ++index) {
            output += static_cast<wchar_t>(numberUpTo(0xFFFF));
        }
    }

    std::size_t remaining() const { return bytes_.size() - position_; }

private:
    std::span<const std::uint8_t> bytes_;
    std::size_t position_ = 0;
};

Entry decodeEntry(Decoder& decoder, std::wstring& names) {
    Entry entry;
    entry.nameOffset = names.size();
    decoder.text(names);
    entry.nameLength = static_cast<std::uint32_t>(names.size() - entry.nameOffset);
    entry.kind = static_cast<EntryKind>(decoder.numberUpTo(static_cast<std::uint64_t>(EntryKind::link)));
    entry.flags = static_cast<std::uint16_t>(decoder.numberUpTo(allFlags));
    entry.modified = decoder.time();
    entry.logicalSize = decoder.number();
    entry.diskSize = decoder.number();
    entry.childCount = static_cast<std::uint32_t>(decoder.numberUpTo(UINT32_MAX));
    return entry;
}

void requireOrderedNames(const ScanResult& result, const Entry& parent) {
    std::wstring_view previous;
    for (std::uint32_t offset = 0; offset < parent.childCount; ++offset) {
        const std::wstring_view name = result.name(static_cast<std::size_t>(parent.firstChild) + offset);
        if (name.empty() || name.find_first_of(L"\\/") != std::wstring_view::npos) {
            throw SnapshotError("The saved scan contains an invalid name");
        }
        if (offset > 0 && name <= previous) {
            throw SnapshotError("The saved scan is not in order");
        }
        previous = name;
    }
}

void linkFamilies(ScanResult& result) {
    std::size_t nextChild = 1;
    for (std::size_t index = 0; index < result.entries.size(); ++index) {
        Entry& entry = result.entries[index];
        if (entry.childCount == 0) {
            continue;
        }
        const bool fits = entry.childCount <= result.entries.size() - nextChild;
        if (entry.kind != EntryKind::directory || nextChild <= index || !fits) {
            throw SnapshotError("The saved scan has a broken folder structure");
        }
        entry.firstChild = static_cast<std::uint32_t>(nextChild);
        for (std::uint32_t offset = 0; offset < entry.childCount; ++offset) {
            result.entries[nextChild++].parent = static_cast<std::uint32_t>(index);
        }
        requireOrderedNames(result, entry);
    }
    if (nextChild != result.entries.size()) {
        throw SnapshotError("The saved scan has entries without a folder");
    }
}

}

bool looksLikeSnapshot(std::span<const std::uint8_t> bytes) {
    return bytes.size() >= magic.size() && std::ranges::equal(bytes.first(magic.size()), magic);
}

std::vector<std::uint8_t> encodeSnapshot(const ScanResult& result) {
    Encoder encoder;
    encoder.raw(magic);
    encoder.text(result.root);
    encoder.text(result.fileSystem);
    encoder.number(static_cast<std::uint64_t>(std::max<std::int64_t>(0, result.scannedAt)));
    encoder.number(result.durationMs);
    encoder.number(result.entries.size());
    for (std::size_t index = 0; index < result.entries.size(); ++index) {
        const Entry& entry = result.entries[index];
        encoder.text(result.name(index));
        encoder.number(static_cast<std::uint64_t>(entry.kind));
        encoder.number(entry.flags);
        encoder.number(static_cast<std::uint64_t>(std::max<std::int64_t>(0, entry.modified)));
        encoder.number(entry.logicalSize);
        encoder.number(entry.diskSize);
        encoder.number(entry.childCount);
    }
    encoder.number(result.issues.size());
    for (const Issue& issue : result.issues) {
        encoder.number(static_cast<std::uint64_t>(issue.kind));
        encoder.number(issue.code);
        encoder.text(issue.path);
    }
    return encoder.finish();
}

ScanResult decodeSnapshot(std::span<const std::uint8_t> bytes) {
    if (!looksLikeSnapshot(bytes)) {
        throw SnapshotError("This is not a Terracube saved scan");
    }
    if (bytes.size() < magic.size() + digestSize) {
        throw SnapshotError("The saved scan ends too early");
    }
    const auto content = bytes.first(bytes.size() - digestSize);
    if (!std::ranges::equal(sha256(content), bytes.last(digestSize))) {
        throw SnapshotError("The saved scan is damaged: its checksum does not match");
    }
    Decoder decoder(content.subspan(magic.size()));
    ScanResult result;
    decoder.text(result.root);
    decoder.text(result.fileSystem);
    result.scannedAt = decoder.time();
    result.durationMs = decoder.number();
    const std::uint64_t entryCount = decoder.numberUpTo(decoder.remaining() / smallestEntry);
    if (entryCount == 0) {
        throw SnapshotError("The saved scan has no entries");
    }
    result.entries.reserve(static_cast<std::size_t>(entryCount));
    for (std::uint64_t index = 0; index < entryCount; ++index) {
        result.entries.push_back(decodeEntry(decoder, result.names));
    }
    if (result.entries.front().kind != EntryKind::directory) {
        throw SnapshotError("The saved scan does not start with a folder");
    }
    linkFamilies(result);
    const std::uint64_t issueCount = decoder.numberUpTo(decoder.remaining());
    for (std::uint64_t index = 0; index < issueCount; ++index) {
        Issue issue;
        issue.kind = static_cast<IssueKind>(decoder.numberUpTo(issueKindCount - 1));
        issue.code = static_cast<std::uint32_t>(decoder.numberUpTo(UINT32_MAX));
        decoder.text(issue.path);
        result.issues.push_back(std::move(issue));
    }
    if (decoder.remaining() != 0) {
        throw SnapshotError("The saved scan has unexpected data at the end");
    }
    computeTotals(result);
    return result;
}

}
