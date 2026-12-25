#include "scanner.hpp"

#include "file_facts.hpp"
#include "text.hpp"
#include "windows_api.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <numeric>
#include <thread>
#include <unordered_map>

namespace terracube {

namespace {

constexpr std::size_t listingBufferSize = 64 * 1024;
constexpr std::size_t longestExtendedPath = 32767;
constexpr auto progressInterval = std::chrono::milliseconds(200);

struct RawFolder;

struct RawEntry {
    std::size_t nameOffset = 0;
    std::uint32_t nameLength = 0;
    EntryKind kind = EntryKind::file;
    std::uint16_t flags = flagNone;
    std::int64_t modified = 0;
    std::uint64_t logicalSize = 0;
    std::uint64_t diskSize = 0;
    FileId id;
    RawFolder* folder = nullptr;

    bool has(EntryFlag flag) const { return (flags & flag) != 0; }
};

struct RawFolder {
    const RawFolder* parent = nullptr;
    std::wstring name;
    std::wstring names;
    std::vector<RawEntry> entries;
    std::vector<Issue> issues;

    std::wstring_view entryName(const RawEntry& entry) const {
        return std::wstring_view(names).substr(entry.nameOffset, entry.nameLength);
    }
};

struct DirectoryRecord {
    std::wstring_view name;
    DWORD attributes = 0;
    DWORD reparseTag = 0;
    std::int64_t modified = 0;
    std::uint64_t logicalSize = 0;
    std::uint64_t diskSize = 0;
    FileId id;
};

struct RootLocation {
    std::wstring path;
    std::wstring fileSystem;
    bool supportsHardLinks = false;
};

bool redirectsElsewhere(DWORD attributes, DWORD reparseTag) {
    return (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 && IsReparseTagNameSurrogate(reparseTag);
}

DWORD tagOf(const FILE_ID_EXTD_DIR_INFO& info) {
    return info.ReparsePointTag;
}

DWORD tagOf(const FILE_ID_BOTH_DIR_INFO& info) {
    return info.EaSize;
}

FileId idOf(const FILE_ID_EXTD_DIR_INFO& info) {
    FileId id;
    static_assert(sizeof(info.FileId) == sizeof(FileId));
    std::memcpy(&id, &info.FileId, sizeof(id));
    return id;
}

FileId idOf(const FILE_ID_BOTH_DIR_INFO& info) {
    return {static_cast<std::uint64_t>(info.FileId.QuadPart), 0};
}

template <typename Info, typename Visitor>
void visitListing(const std::byte* buffer, Visitor& visit) {
    const std::byte* position = buffer;
    for (;;) {
        const Info& info = *reinterpret_cast<const Info*>(position);
        const std::wstring_view name(info.FileName, info.FileNameLength / sizeof(wchar_t));
        if (name != L"." && name != L"..") {
            const bool reparse = (info.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
            visit(DirectoryRecord{name, info.FileAttributes, reparse ? tagOf(info) : 0, info.LastWriteTime.QuadPart,
                                  static_cast<std::uint64_t>(info.EndOfFile.QuadPart),
                                  static_cast<std::uint64_t>(info.AllocationSize.QuadPart), idOf(info)});
        }
        if (info.NextEntryOffset == 0) {
            return;
        }
        position += info.NextEntryOffset;
    }
}

bool lacksExtendedListing(DWORD error) {
    return error == ERROR_INVALID_PARAMETER || error == ERROR_NOT_SUPPORTED || error == ERROR_INVALID_LEVEL ||
           error == ERROR_INVALID_FUNCTION;
}

bool endsListing(DWORD error) {
    return error == ERROR_NO_MORE_FILES || error == ERROR_FILE_NOT_FOUND;
}

template <typename Visitor>
DWORD listDirectory(HANDLE directory, std::byte* buffer, bool& receivedAny, Visitor visit) {
    bool extended = true;
    for (;;) {
        const auto level = extended ? FileIdExtdDirectoryInfo : FileIdBothDirectoryInfo;
        if (!GetFileInformationByHandleEx(directory, level, buffer, static_cast<DWORD>(listingBufferSize))) {
            const DWORD error = GetLastError();
            if (extended && !receivedAny && lacksExtendedListing(error)) {
                extended = false;
                continue;
            }
            return endsListing(error) ? ERROR_SUCCESS : error;
        }
        receivedAny = true;
        if (extended) {
            visitListing<FILE_ID_EXTD_DIR_INFO>(buffer, visit);
        } else {
            visitListing<FILE_ID_BOTH_DIR_INFO>(buffer, visit);
        }
    }
}

std::wstring folderPath(const RawFolder& folder) {
    std::vector<const RawFolder*> chain;
    for (const RawFolder* current = &folder; current != nullptr; current = current->parent) {
        chain.push_back(current);
    }
    std::wstring path = chain.back()->name;
    for (auto step = chain.rbegin() + 1; step != chain.rend(); ++step) {
        if (path.back() != L'\\') {
            path += L'\\';
        }
        path += (*step)->name;
    }
    return path;
}

class FolderScanner {
public:
    FolderScanner(const std::wstring& root, const ScanOptions& options)
        : options_(options), threadCount_(options.threads == 0 ? defaultThreadCount() : options.threads) {
        root_ = &folders_.emplace_back();
        root_->name = root;
        queue_.push_back(root_);
    }

    void run() {
        std::vector<std::jthread> workers;
        try {
            for (unsigned worker = 0; worker < threadCount_; ++worker) {
                workers.emplace_back([this] { work(); });
            }
        } catch (const std::system_error&) {
            if (workers.empty()) {
                throw;
            }
        }
        reportUntilFinished();
        workers.clear();
        if (failure_) {
            std::rethrow_exception(failure_);
        }
    }

    const RawFolder& root() const { return *root_; }

private:
    void reportUntilFinished() {
        std::unique_lock lock(mutex_);
        while (!finished_.wait_for(lock, progressInterval, [this] { return outstanding_ == 0 || failure_; })) {
            if (options_.onProgress) {
                lock.unlock();
                options_.onProgress({files_.load(), scannedFolders_.load()});
                lock.lock();
            }
        }
    }

    void work() {
        try {
            const auto buffer = std::make_unique<std::uint64_t[]>(listingBufferSize / sizeof(std::uint64_t));
            while (RawFolder* folder = takeFolder()) {
                scan(*folder, reinterpret_cast<std::byte*>(buffer.get()));
                finishFolder(*folder);
            }
        } catch (...) {
            const std::lock_guard lock(mutex_);
            if (!failure_) {
                failure_ = std::current_exception();
            }
            available_.notify_all();
            finished_.notify_all();
        }
    }

    RawFolder* takeFolder() {
        std::unique_lock lock(mutex_);
        available_.wait(lock, [this] { return !queue_.empty() || outstanding_ == 0 || failure_; });
        if (queue_.empty() || failure_) {
            return nullptr;
        }
        RawFolder* folder = queue_.back();
        queue_.pop_back();
        return folder;
    }

    void finishFolder(RawFolder& folder) {
        const std::lock_guard lock(mutex_);
        for (RawEntry& entry : folder.entries) {
            if (entry.kind != EntryKind::directory || entry.has(flagCloudOnly)) {
                continue;
            }
            RawFolder& child = folders_.emplace_back();
            child.parent = &folder;
            child.name = folder.entryName(entry);
            entry.folder = &child;
            queue_.push_back(&child);
            ++outstanding_;
        }
        --outstanding_;
        ++scannedFolders_;
        available_.notify_all();
        if (outstanding_ == 0) {
            finished_.notify_all();
        }
    }

    void scan(RawFolder& folder, std::byte* buffer) {
        const std::wstring path = folderPath(folder);
        const auto fail = [&](IssueKind kind, DWORD code) { folder.issues.push_back({kind, code, displayPath(path)}); };
        if (path.size() >= longestExtendedPath) {
            fail(IssueKind::unreadableFolder, ERROR_FILENAME_EXCED_RANGE);
            return;
        }
        constexpr DWORD flags = FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT;
        const UniqueHandle directory(
            CreateFileW(path.c_str(), FILE_LIST_DIRECTORY, shareEverything, nullptr, OPEN_EXISTING, flags, nullptr));
        if (!directory) {
            fail(IssueKind::unreadableFolder, GetLastError());
            return;
        }
        FILE_ATTRIBUTE_TAG_INFO tag{};
        if (GetFileInformationByHandleEx(directory.get(), FileAttributeTagInfo, &tag, sizeof(tag)) &&
            redirectsElsewhere(tag.FileAttributes, tag.ReparseTag)) {
            fail(IssueKind::unreadableFolder, ERROR_REPARSE_TAG_MISMATCH);
            return;
        }
        bool receivedAny = false;
        const DWORD error = listDirectory(directory.get(), buffer, receivedAny, [&](const DirectoryRecord& record) {
            addEntry(folder, path, record);
        });
        if (error != ERROR_SUCCESS) {
            fail(receivedAny ? IssueKind::partialFolder : IssueKind::unreadableFolder, error);
        }
    }

    void addEntry(RawFolder& folder, const std::wstring& path, const DirectoryRecord& record) {
        RawEntry entry;
        entry.nameOffset = folder.names.size();
        entry.nameLength = static_cast<std::uint32_t>(record.name.size());
        entry.modified = record.modified;
        folder.names += record.name;
        if (redirectsElsewhere(record.attributes, record.reparseTag)) {
            entry.kind = EntryKind::link;
        } else if (record.attributes & FILE_ATTRIBUTE_DIRECTORY) {
            entry.kind = EntryKind::directory;
            constexpr DWORD notListedLocally = FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS | FILE_ATTRIBUTE_RECALL_ON_OPEN;
            if (record.attributes & notListedLocally) {
                entry.flags |= flagCloudOnly;
                folder.issues.push_back({IssueKind::cloudFolder, 0, displayPath(joinPath(path, record.name))});
            }
        } else {
            describeFile(entry, path, record);
            ++files_;
        }
        folder.entries.push_back(entry);
    }

    void describeFile(RawEntry& entry, const std::wstring& path, const DirectoryRecord& record) {
        entry.logicalSize = record.logicalSize;
        entry.diskSize = record.diskSize;
        entry.id = record.id;
        entry.flags |= (record.attributes & FILE_ATTRIBUTE_SPARSE_FILE) ? flagSparse : flagNone;
        entry.flags |= (record.attributes & FILE_ATTRIBUTE_COMPRESSED) ? flagCompressed : flagNone;
        if (record.attributes & cloudAttributes) {
            entry.flags |= flagCloudOnly;
            return;
        }
        const bool hidesStoredSize = entry.logicalSize > 0 && entry.diskSize == 0;
        if (options_.exactSizes || hidesStoredSize) {
            if (const auto sizes = readCurrentSizes(joinPath(path, record.name))) {
                entry.logicalSize = sizes->logicalSize;
                entry.diskSize = sizes->diskSize;
            }
        }
        if (entry.has(flagSparse) || entry.has(flagCompressed)) {
            if (const auto stored = readStoredSize(joinPath(path, record.name))) {
                entry.diskSize = *stored;
            }
        }
    }

    const ScanOptions& options_;
    unsigned threadCount_;
    std::deque<RawFolder> folders_;
    RawFolder* root_ = nullptr;
    std::vector<RawFolder*> queue_;
    std::size_t outstanding_ = 1;
    std::exception_ptr failure_;
    std::mutex mutex_;
    std::condition_variable available_;
    std::condition_variable finished_;
    std::atomic<std::uint64_t> files_{0};
    std::atomic<std::uint64_t> scannedFolders_{0};
};

Entry makeEntry(ScanResult& result, const RawFolder& folder, const RawEntry& raw, std::uint32_t parent) {
    Entry entry;
    entry.nameOffset = result.names.size();
    entry.nameLength = raw.nameLength;
    entry.parent = parent;
    entry.kind = raw.kind;
    entry.flags = raw.flags;
    entry.modified = raw.modified;
    entry.logicalSize = raw.logicalSize;
    entry.diskSize = raw.diskSize;
    entry.id = raw.id;
    result.names += folder.entryName(raw);
    return entry;
}

void flatten(ScanResult& result, const RawFolder& root) {
    Entry rootEntry;
    rootEntry.kind = EntryKind::directory;
    result.entries.push_back(rootEntry);
    std::vector<const RawFolder*> sources{&root};
    for (std::size_t index = 0; index < result.entries.size(); ++index) {
        const RawFolder* folder = sources[index];
        if (folder == nullptr) {
            continue;
        }
        std::vector<std::size_t> order(folder->entries.size());
        std::iota(order.begin(), order.end(), std::size_t{0});
        std::ranges::sort(order, {}, [&](std::size_t item) { return folder->entryName(folder->entries[item]); });
        result.entries[index].firstChild = static_cast<std::uint32_t>(result.entries.size());
        result.entries[index].childCount = static_cast<std::uint32_t>(order.size());
        for (const std::size_t item : order) {
            const RawEntry& raw = folder->entries[item];
            result.entries.push_back(makeEntry(result, *folder, raw, static_cast<std::uint32_t>(index)));
            sources.push_back(raw.folder);
        }
        if (!folder->issues.empty()) {
            const bool ownFailure = std::ranges::any_of(
                folder->issues, [](const Issue& issue) { return issue.kind != IssueKind::cloudFolder; });
            result.entries[index].flags |= ownFailure ? flagUnreadable : flagNone;
            result.issues.insert(result.issues.end(), folder->issues.begin(), folder->issues.end());
        }
    }
    std::ranges::sort(result.issues, {}, &Issue::path);
}

struct FileIdHash {
    std::size_t operator()(const FileId& id) const {
        return std::hash<std::uint64_t>{}(id.low ^ (id.high * 0x9E3779B97F4A7C15ull));
    }
};

bool isUsableId(const FileId& id) {
    constexpr std::uint64_t unavailable = ~0ull;
    return id != FileId{} && id != FileId{unavailable, 0} && id != FileId{unavailable, unavailable};
}

void countHardLinksOnce(ScanResult& result) {
    std::unordered_map<FileId, std::vector<std::uint32_t>, FileIdHash> repeated;
    std::unordered_map<FileId, std::uint32_t, FileIdHash> owners;
    owners.reserve(result.entries.size());
    for (std::uint32_t index = 0; index < result.entries.size(); ++index) {
        const Entry& entry = result.entries[index];
        if (entry.kind != EntryKind::file || !isUsableId(entry.id)) {
            continue;
        }
        const auto [owner, inserted] = owners.try_emplace(entry.id, index);
        if (!inserted) {
            repeated[entry.id].push_back(index);
        }
    }
    for (const auto& [id, repeats] : repeated) {
        Entry& owner = result.entries[owners.at(id)];
        owner.flags |= flagHardLinked;
        if (!owner.has(flagCloudOnly) && !owner.has(flagSparse) && !owner.has(flagCompressed)) {
            if (const auto sizes = readCurrentSizes(extendedPath(result.path(owners.at(id))))) {
                owner.logicalSize = sizes->logicalSize;
                owner.diskSize = sizes->diskSize;
            }
        }
        for (const std::uint32_t index : repeats) {
            Entry& entry = result.entries[index];
            entry.flags |= flagHardLinked | flagHardLinkRepeat;
            entry.logicalSize = owner.logicalSize;
            entry.diskSize = owner.diskSize;
        }
    }
}

std::wstring finalPath(HANDLE handle, const std::wstring& fallback) {
    const DWORD needed = GetFinalPathNameByHandleW(handle, nullptr, 0, FILE_NAME_NORMALIZED);
    if (needed == 0) {
        return fallback;
    }
    std::wstring path(needed, L'\0');
    const DWORD written = GetFinalPathNameByHandleW(handle, path.data(), needed, FILE_NAME_NORMALIZED);
    if (written == 0 || written >= needed) {
        return fallback;
    }
    path.resize(written);
    return path;
}

RootLocation locateRoot(std::wstring_view folder) {
    const std::wstring requested = extendedPath(absolutePath(folder));
    const std::string shown = toUtf8(displayPath(requested));
    const UniqueHandle handle(CreateFileW(requested.c_str(), FILE_READ_ATTRIBUTES, shareEverything, nullptr,
                                          OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr));
    if (!handle) {
        throw SystemError("Cannot open " + shown, GetLastError());
    }
    FILE_BASIC_INFO basic{};
    if (!GetFileInformationByHandleEx(handle.get(), FileBasicInfo, &basic, sizeof(basic))) {
        throw SystemError("Cannot inspect " + shown, GetLastError());
    }
    if ((basic.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        throw std::invalid_argument(shown + " is a file, not a folder");
    }
    RootLocation location;
    location.path = finalPath(handle.get(), requested);
    wchar_t fileSystem[MAX_PATH + 1] = {};
    DWORD features = 0;
    if (GetVolumeInformationByHandleW(handle.get(), nullptr, 0, nullptr, nullptr, &features, fileSystem,
                                      static_cast<DWORD>(std::size(fileSystem)))) {
        location.fileSystem = fileSystem;
        location.supportsHardLinks = (features & FILE_SUPPORTS_HARD_LINKS) != 0;
    }
    return location;
}

}

unsigned defaultThreadCount() {
    return std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
}

ScanResult scanFolder(std::wstring_view folder, const ScanOptions& options) {
    exposeCloudPlaceholders();
    const auto started = std::chrono::steady_clock::now();
    const RootLocation location = locateRoot(folder);
    ScanResult result;
    result.root = displayPath(location.path);
    result.fileSystem = location.fileSystem;
    result.scannedAt = currentFileTime();
    FolderScanner scanner(location.path, options);
    scanner.run();
    const RawFolder& root = scanner.root();
    if (root.entries.empty() && !root.issues.empty()) {
        throw SystemError("Cannot list " + toUtf8(result.root), root.issues.front().code);
    }
    flatten(result, root);
    if (location.supportsHardLinks) {
        countHardLinksOnce(result);
    } else {
        for (Entry& entry : result.entries) {
            entry.id = {};
        }
    }
    computeTotals(result);
    const auto elapsed = std::chrono::steady_clock::now() - started;
    result.durationMs =
        static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count());
    return result;
}

}
