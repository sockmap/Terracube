#include "duplicates.hpp"
#include "scanner.hpp"
#include "temporary_tree.hpp"
#include "windows_api.hpp"

#include <winternl.h>

#include <cfapi.h>
#include <doctest/doctest.h>

#include <atomic>

using namespace terracube;
using namespace terracube::test;

namespace {

std::atomic<int> downloads{0};

void CALLBACK countDownload(const CF_CALLBACK_INFO*, const CF_CALLBACK_PARAMETERS*) {
    ++downloads;
}

class SyncRoot {
public:
    explicit SyncRoot(const std::wstring& path) : path_(path) {
        CF_SYNC_REGISTRATION registration{};
        registration.StructSize = sizeof(registration);
        registration.ProviderName = L"TerracubeTest";
        registration.ProviderVersion = L"1.0";
        CF_SYNC_POLICIES policies{};
        policies.StructSize = sizeof(policies);
        policies.Hydration.Primary = CF_HYDRATION_POLICY_FULL;
        policies.Population.Primary = CF_POPULATION_POLICY_ALWAYS_FULL;
        REQUIRE(SUCCEEDED(CfRegisterSyncRoot(path_.c_str(), &registration, &policies, CF_REGISTER_FLAG_NONE)));
        registered_ = true;
        const CF_CALLBACK_REGISTRATION callbacks[] = {{CF_CALLBACK_TYPE_FETCH_DATA, countDownload},
                                                      CF_CALLBACK_REGISTRATION_END};
        REQUIRE(SUCCEEDED(CfConnectSyncRoot(path_.c_str(), callbacks, nullptr, CF_CONNECT_FLAG_NONE, &connection_)));
        connected_ = true;
    }

    ~SyncRoot() {
        if (connected_) {
            CfDisconnectSyncRoot(connection_);
        }
        if (registered_) {
            CfUnregisterSyncRoot(path_.c_str());
        }
    }

    SyncRoot(const SyncRoot&) = delete;
    SyncRoot& operator=(const SyncRoot&) = delete;

    void placeholder(const wchar_t* name, std::int64_t size) const {
        CF_PLACEHOLDER_CREATE_INFO info{};
        info.RelativeFileName = name;
        info.FsMetadata.FileSize.QuadPart = size;
        info.FsMetadata.BasicInfo.FileAttributes = FILE_ATTRIBUTE_NORMAL;
        info.FsMetadata.BasicInfo.LastWriteTime.QuadPart = currentFileTime();
        info.FileIdentity = name;
        info.FileIdentityLength = static_cast<DWORD>(wcslen(name) * sizeof(wchar_t));
        info.Flags = CF_PLACEHOLDER_CREATE_FLAG_MARK_IN_SYNC;
        REQUIRE(SUCCEEDED(CfCreatePlaceholders(path_.c_str(), &info, 1, CF_CREATE_FLAG_NONE, nullptr)));
    }

private:
    std::wstring path_;
    CF_CONNECTION_KEY connection_{};
    bool registered_ = false;
    bool connected_ = false;
};

}

TEST_CASE("cloud placeholders are measured, never downloaded") {
    const TemporaryTree tree;
    const std::wstring root = tree.folder(L"cloud");
    const SyncRoot cloud(root);
    constexpr std::int64_t size = 5'000'000;
    cloud.placeholder(L"movie.mp4", size);
    cloud.placeholder(L"movie copy.mp4", size);
    tree.file(L"cloud\\local.bin", 30'000, 'x');

    for (const bool exact : {false, true}) {
        const ScanResult scan = scanFolder(tree.path(), {.exactSizes = exact});
        CHECK(scan.issues.empty());
        CHECK(scan.rootEntry().fileCount == 3);
        CHECK(scan.rootEntry().totalLogical == 2 * size + 30'000);
        CHECK(scan.rootEntry().totalDisk < 100'000);
        const DuplicateReport report = findDuplicates(scan);
        CHECK(report.cloudFilesSkipped == 2);
        CHECK(report.groups.empty());
    }
    CHECK(downloads == 0);
    const DWORD attributes = GetFileAttributesW((root + L"\\movie.mp4").c_str());
    CHECK((attributes & FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS) != 0);
}
