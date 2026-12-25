#include "compare.hpp"

#include "text.hpp"

#include <algorithm>
#include <limits>

namespace terracube {

namespace {

struct Pair {
    std::uint32_t before;
    std::uint32_t after;
};

std::int64_t signedDifference(std::uint64_t before, std::uint64_t after) {
    constexpr std::uint64_t limit = std::numeric_limits<std::int64_t>::max();
    return after >= before ? static_cast<std::int64_t>(std::min(after - before, limit))
                           : -static_cast<std::int64_t>(std::min(before - after, limit));
}

class Comparer {
public:
    Comparer(const ScanResult& before, const ScanResult& after) : before_(before), after_(after) {}

    Comparison run() {
        describeTotals();
        pending_.push_back({0, 0});
        while (!pending_.empty()) {
            const Pair pair = pending_.back();
            pending_.pop_back();
            compareFolder(pair);
        }
        sortByImpact(comparison_.folders);
        sortByImpact(comparison_.files);
        return std::move(comparison_);
    }

private:
    void describeTotals() {
        const Entry& before = before_.rootEntry();
        const Entry& after = after_.rootEntry();
        comparison_.rootBefore = before_.root;
        comparison_.rootAfter = after_.root;
        comparison_.differentRoots = lowerCase(before_.root) != lowerCase(after_.root);
        comparison_.scannedBefore = before_.scannedAt;
        comparison_.scannedAfter = after_.scannedAt;
        comparison_.diskBefore = before.totalDisk;
        comparison_.diskAfter = after.totalDisk;
        comparison_.diskDelta = signedDifference(before.totalDisk, after.totalDisk);
        comparison_.logicalDelta = signedDifference(before.totalLogical, after.totalLogical);
        comparison_.fileDelta = signedDifference(before.fileCount, after.fileCount);
    }

    void compareFolder(const Pair& pair) {
        const Entry& before = before_.entries[pair.before];
        const Entry& after = after_.entries[pair.after];
        direct_ = Change{after_.path(pair.after), ChangeState::changed, 0, 0, 0, 0};
        std::uint32_t left = 0;
        std::uint32_t right = 0;
        while (left < before.childCount || right < after.childCount) {
            const std::uint32_t leftIndex = before.firstChild + left;
            const std::uint32_t rightIndex = after.firstChild + right;
            const bool leftDone = left == before.childCount;
            const bool rightDone = right == after.childCount;
            const int order = leftDone ? 1 : rightDone ? -1 : before_.name(leftIndex).compare(after_.name(rightIndex));
            if (order < 0) {
                recordOneSided(before_, leftIndex, ChangeState::removed);
                ++left;
            } else if (order > 0) {
                recordOneSided(after_, rightIndex, ChangeState::added);
                ++right;
            } else {
                recordMatch({leftIndex, rightIndex});
                ++left;
                ++right;
            }
        }
        direct_.diskDelta = signedDifference(direct_.diskBefore, direct_.diskAfter);
        direct_.logicalDelta = signedDifference(logicalBefore_, logicalAfter_);
        logicalBefore_ = 0;
        logicalAfter_ = 0;
        if (direct_.diskDelta != 0 || direct_.logicalDelta != 0) {
            comparison_.folders.push_back(std::move(direct_));
        }
    }

    void recordMatch(const Pair& pair) {
        const Entry& before = before_.entries[pair.before];
        const Entry& after = after_.entries[pair.after];
        const bool beforeFolder = before.kind == EntryKind::directory;
        const bool afterFolder = after.kind == EntryKind::directory;
        if (beforeFolder && afterFolder) {
            pending_.push_back(pair);
        } else if (beforeFolder || afterFolder) {
            recordOneSided(before_, pair.before, ChangeState::removed);
            recordOneSided(after_, pair.after, ChangeState::added);
        } else {
            addDirect(before, after);
            if (before.totalDisk != after.totalDisk || before.totalLogical != after.totalLogical) {
                comparison_.files.push_back(describe(after_.path(pair.after), ChangeState::changed, before, after));
            }
        }
    }

    void recordOneSided(const ScanResult& scan, std::uint32_t index, ChangeState state) {
        const Entry& entry = scan.entries[index];
        const Entry nothing;
        const bool added = state == ChangeState::added;
        const Entry& before = added ? nothing : entry;
        const Entry& after = added ? entry : nothing;
        const Change change = describe(scan.path(index), state, before, after);
        if (entry.kind == EntryKind::directory) {
            if (entry.totalDisk != 0 || entry.totalLogical != 0) {
                comparison_.folders.push_back(change);
            }
            return;
        }
        addDirect(before, after);
        if (entry.totalDisk != 0 || entry.totalLogical != 0) {
            comparison_.files.push_back(change);
        }
    }

    void addDirect(const Entry& before, const Entry& after) {
        direct_.diskBefore = saturatingAdd(direct_.diskBefore, before.totalDisk);
        direct_.diskAfter = saturatingAdd(direct_.diskAfter, after.totalDisk);
        logicalBefore_ = saturatingAdd(logicalBefore_, before.totalLogical);
        logicalAfter_ = saturatingAdd(logicalAfter_, after.totalLogical);
    }

    static Change describe(std::wstring path, ChangeState state, const Entry& before, const Entry& after) {
        return {std::move(path),
                state,
                signedDifference(before.totalDisk, after.totalDisk),
                signedDifference(before.totalLogical, after.totalLogical),
                before.totalDisk,
                after.totalDisk};
    }

    static void sortByImpact(std::vector<Change>& changes) {
        std::ranges::sort(changes, [](const Change& left, const Change& right) {
            if (left.diskDelta != right.diskDelta) {
                return left.diskDelta > right.diskDelta;
            }
            return left.logicalDelta != right.logicalDelta ? left.logicalDelta > right.logicalDelta
                                                           : left.path < right.path;
        });
    }

    const ScanResult& before_;
    const ScanResult& after_;
    Comparison comparison_;
    Change direct_;
    std::uint64_t logicalBefore_ = 0;
    std::uint64_t logicalAfter_ = 0;
    std::vector<Pair> pending_;
};

}

const char* changeStateName(ChangeState state) {
    switch (state) {
    case ChangeState::changed: return "changed";
    case ChangeState::added: return "added";
    case ChangeState::removed: return "removed";
    }
    return "unknown";
}

Comparison compareScans(const ScanResult& before, const ScanResult& after) {
    return Comparer(before, after).run();
}

}
