#include "duplicates.hpp"

#include "file_facts.hpp"
#include "parallel.hpp"
#include "windows_api.hpp"

#include <algorithm>
#include <atomic>
#include <map>
#include <optional>
#include <unordered_map>

namespace terracube {

namespace {

constexpr std::uint64_t edgeSize = 16 * 1024;
constexpr std::uint64_t smallFileSize = edgeSize * 2;
constexpr std::size_t readSize = 1024 * 1024;
constexpr unsigned mostReaders = 4;

enum class Extent { edges, whole };

struct Candidate {
    std::uint32_t index = 0;
    std::optional<Digest> digest;
    std::optional<Issue> issue;
};

struct Identity {
    std::uint64_t size = 0;
    std::int64_t modified = 0;
    bool operator==(const Identity&) const = default;
};

std::optional<Identity> readIdentity(HANDLE file) {
    FILE_STANDARD_INFO standard{};
    FILE_BASIC_INFO basic{};
    if (!GetFileInformationByHandleEx(file, FileStandardInfo, &standard, sizeof(standard)) ||
        !GetFileInformationByHandleEx(file, FileBasicInfo, &basic, sizeof(basic))) {
        return std::nullopt;
    }
    return Identity{static_cast<std::uint64_t>(standard.EndOfFile.QuadPart), basic.LastWriteTime.QuadPart};
}

class ContentReader {
public:
    ContentReader(const ScanResult& result, std::atomic<std::uint64_t>& bytesRead)
        : result_(result), bytesRead_(bytesRead) {}

    void digest(Candidate& candidate, Extent extent) const {
        candidate.digest.reset();
        const Entry& entry = result_.entries[candidate.index];
        const std::wstring path = result_.path(candidate.index);
        const auto fail = [&](IssueKind kind, DWORD code) { candidate.issue = Issue{kind, code, path}; };
        constexpr DWORD flags = FILE_FLAG_OPEN_NO_RECALL | FILE_FLAG_SEQUENTIAL_SCAN;
        const UniqueHandle file(CreateFileW(extendedPath(path).c_str(), GENERIC_READ, shareEverything, nullptr,
                                            OPEN_EXISTING, flags, nullptr));
        if (!file) {
            fail(IssueKind::unreadableFile, GetLastError());
            return;
        }
        if (!isSameLocalFile(file.get(), entry)) {
            fail(IssueKind::changedFile, 0);
            return;
        }
        const auto before = readIdentity(file.get());
        if (!before || before->size != entry.logicalSize) {
            fail(IssueKind::changedFile, 0);
            return;
        }
        Sha256 hash;
        const bool whole = extent == Extent::whole || entry.logicalSize <= smallFileSize;
        const DWORD error = whole ? hashRange(file.get(), hash, 0, entry.logicalSize)
                                  : hashEdges(file.get(), hash, entry.logicalSize);
        if (error != ERROR_SUCCESS) {
            fail(error == ERROR_HANDLE_EOF ? IssueKind::changedFile : IssueKind::unreadableFile, error);
            return;
        }
        if (readIdentity(file.get()) != before) {
            fail(IssueKind::changedFile, 0);
            return;
        }
        candidate.digest = hash.finish();
    }

private:
    static bool isSameLocalFile(HANDLE file, const Entry& entry) {
        FILE_ATTRIBUTE_TAG_INFO tag{};
        if (!GetFileInformationByHandleEx(file, FileAttributeTagInfo, &tag, sizeof(tag)) ||
            (tag.FileAttributes & cloudAttributes) != 0) {
            return false;
        }
        const auto id = readFileId(file);
        return entry.id == FileId{} || (id && *id == entry.id);
    }

    DWORD hashEdges(HANDLE file, Sha256& hash, std::uint64_t size) const {
        const DWORD error = hashRange(file, hash, 0, edgeSize);
        return error != ERROR_SUCCESS ? error : hashRange(file, hash, size - edgeSize, edgeSize);
    }

    DWORD hashRange(HANDLE file, Sha256& hash, std::uint64_t offset, std::uint64_t length) const {
        LARGE_INTEGER position;
        position.QuadPart = static_cast<LONGLONG>(offset);
        if (!SetFilePointerEx(file, position, nullptr, FILE_BEGIN)) {
            return GetLastError();
        }
        std::vector<std::uint8_t> buffer(static_cast<std::size_t>(std::min<std::uint64_t>(length, readSize)));
        while (length > 0) {
            const DWORD wanted = static_cast<DWORD>(std::min<std::uint64_t>(length, buffer.size()));
            DWORD received = 0;
            if (!ReadFile(file, buffer.data(), wanted, &received, nullptr)) {
                return GetLastError();
            }
            if (received == 0) {
                return ERROR_HANDLE_EOF;
            }
            hash.update(std::span(buffer.data(), received));
            bytesRead_ += received;
            length -= received;
        }
        return ERROR_SUCCESS;
    }

    const ScanResult& result_;
    std::atomic<std::uint64_t>& bytesRead_;
};

using Groups = std::vector<std::vector<Candidate>>;

Groups groupBySize(const ScanResult& result, DuplicateReport& report) {
    std::map<std::uint64_t, std::vector<Candidate>> bySize;
    const std::uint64_t minimum = std::max<std::uint64_t>(1, report.minimumSize);
    for (std::uint32_t index = 0; index < result.entries.size(); ++index) {
        const Entry& entry = result.entries[index];
        if (entry.kind != EntryKind::file || entry.has(flagHardLinkRepeat) || entry.logicalSize < minimum) {
            continue;
        }
        if (entry.has(flagCloudOnly)) {
            ++report.cloudFilesSkipped;
            continue;
        }
        bySize[entry.logicalSize].push_back({index, std::nullopt, std::nullopt});
    }
    Groups groups;
    for (auto& [size, candidates] : bySize) {
        if (candidates.size() > 1) {
            report.sameSizeFiles += candidates.size();
            groups.push_back(std::move(candidates));
        }
    }
    return groups;
}

void digestAll(Groups& groups, const ContentReader& reader, Extent extent, unsigned threads, DuplicateReport& report) {
    std::vector<Candidate*> pending;
    for (auto& group : groups) {
        for (Candidate& candidate : group) {
            pending.push_back(&candidate);
        }
    }
    parallelFor(pending.size(), threads, [&](std::size_t item) { reader.digest(*pending[item], extent); });
    for (Candidate* candidate : pending) {
        if (candidate->issue) {
            report.issues.push_back(std::move(*candidate->issue));
            candidate->issue.reset();
        }
    }
}

Groups splitByDigest(const Groups& groups) {
    Groups split;
    for (const auto& group : groups) {
        std::map<Digest, std::vector<Candidate>> byDigest;
        for (const Candidate& candidate : group) {
            if (candidate.digest) {
                byDigest[*candidate.digest].push_back(candidate);
            }
        }
        for (auto& [digest, candidates] : byDigest) {
            if (candidates.size() > 1) {
                split.push_back(std::move(candidates));
            }
        }
    }
    return split;
}

DuplicateGroup describeGroup(const ScanResult& result, const std::vector<Candidate>& candidates) {
    DuplicateGroup group;
    group.digest = *candidates.front().digest;
    group.fileSize = result.entries[candidates.front().index].logicalSize;
    std::uint64_t total = 0;
    std::uint64_t largest = 0;
    for (const Candidate& candidate : candidates) {
        const std::uint64_t size = result.entries[candidate.index].diskSize;
        group.entries.push_back(candidate.index);
        total = saturatingAdd(total, size);
        largest = std::max(largest, size);
    }
    group.reclaimable = total - largest;
    return group;
}

}

DuplicateReport findDuplicates(const ScanResult& result, const DuplicateOptions& options) {
    exposeCloudPlaceholders();
    DuplicateReport report;
    report.minimumSize = options.minimumSize;
    const unsigned threads = options.threads == 0 ? mostReaders : options.threads;
    std::atomic<std::uint64_t> bytesRead{0};
    const ContentReader reader(result, bytesRead);

    Groups groups = groupBySize(result, report);
    digestAll(groups, reader, Extent::edges, threads, report);
    groups = splitByDigest(groups);

    Groups complete;
    Groups needWholeRead;
    for (auto& group : groups) {
        const std::uint64_t size = result.entries[group.front().index].logicalSize;
        report.fullyHashedFiles += group.size();
        (size <= smallFileSize ? complete : needWholeRead).push_back(std::move(group));
    }
    digestAll(needWholeRead, reader, Extent::whole, threads, report);
    for (auto& group : splitByDigest(needWholeRead)) {
        complete.push_back(std::move(group));
    }

    for (const auto& group : complete) {
        report.groups.push_back(describeGroup(result, group));
        report.reclaimable = saturatingAdd(report.reclaimable, report.groups.back().reclaimable);
    }
    std::ranges::sort(report.groups, [](const DuplicateGroup& left, const DuplicateGroup& right) {
        return left.reclaimable != right.reclaimable ? left.reclaimable > right.reclaimable
                                                     : left.entries.front() < right.entries.front();
    });
    std::ranges::sort(report.issues, {}, &Issue::path);
    report.bytesRead = bytesRead;
    return report;
}

}
