#include <doctest/doctest.h>

#include <multigauge/Runtime.h>
#include <multigauge/package/Manager.h>
#include "MemoryFileSystem.h"

namespace {

class PackageFileSystem final : public mg::test::MemoryFileSystem {
public:
    bool failPackageScan = false;

    bool listDirectories(const std::string& path, std::vector<std::string>& out) override {
        if (failPackageScan && path == "/data/packages") {
            out.clear();
            return false;
        }
        return MemoryFileSystem::listDirectories(path, out);
    }
};

class TestClock final : public mg::io::Time {
public:
    std::chrono::microseconds elapsed() const override { return {}; }
};

constexpr auto ValidManifest =
    R"({"name":"Installed","author":"A","description":"D","faces":[{"id":"face","name":"Face"}]})";

} // namespace

TEST_CASE("missing package directory is an empty ready library") {
    mg::ValueRegistry valueRegistry;
    PackageFileSystem fs;
    mg::package::Manager packages(fs, "/data", valueRegistry);
    std::vector<mg::PackageSummary> summaries;
    CHECK_FALSE(packages.listPackages(summaries));
    REQUIRE(packages.rebuildLibrary());
    REQUIRE(packages.listPackages(summaries));
    CHECK(summaries.empty());
}

TEST_CASE("package scan failure preserves a previous ready cache") {
    mg::ValueRegistry valueRegistry;
    PackageFileSystem fs;
    REQUIRE(fs.writeText("/data/packages/installed/manifest.json", ValidManifest));
    REQUIRE(fs.writeText("/data/packages/malformed/manifest.json", "{"));
    mg::package::Manager packages(fs, "/data", valueRegistry);
    fs.failPackageScan = true;
    std::vector<mg::PackageSummary> summaries;
    CHECK_FALSE(packages.rebuildLibrary());
    CHECK_FALSE(packages.listPackages(summaries));

    fs.failPackageScan = false;
    REQUIRE(packages.rebuildLibrary());
    REQUIRE(packages.listPackages(summaries));
    REQUIRE(summaries.size() == 1);
    CHECK(summaries.front().id == "installed");
    const auto oldIndex = fs.files.at("/data/library.json");

    fs.failPackageScan = true;
    CHECK_FALSE(packages.rebuildLibrary());
    REQUIRE(packages.listPackages(summaries));
    REQUIRE(summaries.size() == 1);
    CHECK(summaries.front().id == "installed");
    CHECK(fs.files.at("/data/library.json") == oldIndex);

    fs.failPackageScan = false;
    REQUIRE(packages.rebuildLibrary());
    CHECK(fs.exists("/data/packages/installed/manifest.json"));
}

TEST_CASE("derived index write failure does not invalidate the rebuilt cache") {
    mg::ValueRegistry valueRegistry;
    PackageFileSystem fs;
    REQUIRE(fs.writeText("/data/packages/installed/manifest.json", ValidManifest));
    mg::package::Manager packages(fs, "/data", valueRegistry);
    SUBCASE("temporary index write fails") { fs.writeBudget = 0; }
    SUBCASE("index rename fails") { fs.failRename = true; }
    REQUIRE(packages.rebuildLibrary());
    std::vector<mg::PackageSummary> summaries;
    REQUIRE(packages.listPackages(summaries));
    REQUIRE(summaries.size() == 1);
    CHECK(summaries.front().name == "Installed");
    CHECK_FALSE(fs.exists("/data/library.json"));
}

TEST_CASE("runtime can retry after a required package cache failure") {
    PackageFileSystem fs;
    REQUIRE(fs.writeText("/data/packages/installed/manifest.json", ValidManifest));
    TestClock clock;
    mg::Runtime runtime(fs, clock, {.dataRoot = "/data"});
    fs.failPackageScan = true;
    CHECK_FALSE(runtime.init());
    CHECK_FALSE(runtime.initialized());
    runtime.frame();

    fs.failPackageScan = false;
    REQUIRE(runtime.init());
    CHECK(runtime.initialized());
    std::vector<mg::PackageSummary> summaries;
    REQUIRE(runtime.packages().listPackages(summaries));
    REQUIRE(summaries.size() == 1);
    CHECK(summaries.front().id == "installed");
    runtime.shutdown();
    CHECK_FALSE(runtime.initialized());
}
