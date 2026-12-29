#include <doctest/doctest.h>

#include <multigauge/Runtime.h>
#include "MemoryFileSystem.h"
#include "TextGraphicsContext.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace {

class TestClock final : public mg::io::Time {
public:
    std::chrono::microseconds elapsed() const override { return {}; }
};

class CapturingLogger final : public mg::io::Logger {
public:
    struct Entry {
        mg::io::LogLevel level;
        std::string tag;
        std::string message;
    };

    bool initSucceeds = true;
    unsigned initCalls = 0;
    std::vector<Entry> entries;

    bool init() override {
        ++initCalls;
        return initSucceeds;
    }

    bool contains(std::string_view tag, std::string_view message) const {
        return std::any_of(entries.begin(), entries.end(), [&](const Entry& entry) {
            return entry.tag == tag && entry.message.find(message) != std::string::npos;
        });
    }

protected:
    void _log(mg::io::LogLevel level, const char* tag, const char* format, va_list args) override {
        char message[256];
        std::vsnprintf(message, sizeof(message), format, args);
        entries.push_back({level, tag ? tag : "", message});
    }
};

} // namespace

TEST_CASE("runtime managers retain their own borrowed logger while another runtime is alive") {
    TextGraphicsContext graphics;
    mg::test::MemoryFileSystem firstFs;
    TestClock clock;
    CapturingLogger firstLogger;
    mg::Runtime first(firstFs, clock, {}, &firstLogger);
    REQUIRE(first.init());
    CHECK(firstLogger.initCalls == 1);

    std::vector<mg::PackageSummary> summaries;
    {
        mg::test::MemoryFileSystem secondFs;
        CapturingLogger secondLogger;
        mg::Runtime second(secondFs, clock, {}, &secondLogger);
        REQUIRE(second.init());
        CHECK(secondLogger.initCalls == 1);
        firstLogger.entries.clear();
        secondLogger.entries.clear();

        REQUIRE(first.packages().listPackages(summaries));
        CHECK(firstLogger.contains("PackageManager", "listPackages: packages=0"));
        CHECK(secondLogger.entries.empty());
        const auto firstCount = firstLogger.entries.size();
        REQUIRE(second.packages().listPackages(summaries));
        CHECK(secondLogger.contains("PackageManager", "listPackages: packages=0"));
        CHECK(firstLogger.entries.size() == firstCount);

        CHECK(first.recordings().flush() == mg::RecordingManager::Error::NotRecording);
        CHECK(firstLogger.contains("RecordingManager::flush", "Not recording."));
#if MG_BUILD_EDITOR
        CHECK_FALSE(first.editors().getHierarchy({}).ok);
        CHECK(firstLogger.contains("EditorManager", "Invalid editor ID"));
#endif

        const std::uint8_t badBmp[]{'B', 'M'};
        REQUIRE(firstFs.writeBytes("/assets/images/bad.bmp", badBmp, sizeof(badBmp)));
        const auto secondCount = secondLogger.entries.size();
        const auto contextId = first.contexts().add(graphics);
        REQUIRE(contextId.valid());
        CHECK_FALSE(first.navigation().showGauge(contextId,
            std::string(R"({"children":[{"type":"image","path":"bad.bmp"}]})")));
        CHECK(firstLogger.contains("BMP", "Truncated BMP header"));
        CHECK(firstLogger.contains("AssetManager::loadImage", "Failed to decode image"));
        CHECK(secondLogger.entries.size() == secondCount);
        REQUIRE(first.contexts().remove(contextId));
    }

    firstLogger.entries.clear();
    REQUIRE(first.packages().listPackages(summaries));
    CHECK(firstLogger.contains("PackageManager", "listPackages"));
}

TEST_CASE("failed and null logger initialization cannot replace another runtime's sink") {
    mg::test::MemoryFileSystem firstFs;
    TestClock clock;
    CapturingLogger firstLogger;
    mg::Runtime first(firstFs, clock, {}, &firstLogger);
    REQUIRE(first.init());
    firstLogger.entries.clear();

    {
        mg::test::MemoryFileSystem failedFs;
        CapturingLogger failedLogger;
        failedLogger.initSucceeds = false;
        mg::Runtime failed(failedFs, clock, {}, &failedLogger);
        CHECK_FALSE(failed.init());
        CHECK_FALSE(failed.initialized());
        CHECK(failedLogger.initCalls == 1);
        CHECK(failedLogger.entries.empty());
        CHECK(firstLogger.entries.empty());
    }
    {
        mg::test::MemoryFileSystem quietFs;
        mg::Runtime quiet(quietFs, clock);
        REQUIRE(quiet.init());
        std::vector<mg::PackageSummary> summaries;
        REQUIRE(quiet.packages().listPackages(summaries));
        CHECK(quiet.recordings().flush() == mg::RecordingManager::Error::NotRecording);
        CHECK(firstLogger.entries.empty());
    }

    std::vector<mg::PackageSummary> summaries;
    REQUIRE(first.packages().listPackages(summaries));
    CHECK(firstLogger.contains("PackageManager", "listPackages"));
}
