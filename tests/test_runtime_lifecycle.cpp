#include <doctest/doctest.h>
#include <lodepng.h>

#include "MemoryFileSystem.h"
#include "ProviderLifetimeFixture.h"
#include "TextGraphicsContext.h"

#include <multigauge/Runtime.h>
#include <multigauge/io/Base64.h>
#include <multigauge/runtime/SavedRecordingReader.h>
#include <multigauge/screens/Screen.h>

#include <new>
#include <stdexcept>

namespace {
using namespace std::chrono_literals;

struct TestClock final : mg::io::Time {
    std::chrono::microseconds now = 100ms;
    mutable unsigned calls = 0;
    enum class Failure { None, Allocation, Unexpected } failure = Failure::None;

    std::chrono::microseconds elapsed() const override {
        ++calls;
        if (failure == Failure::Allocation) throw std::bad_alloc{};
        if (failure == Failure::Unexpected) throw std::runtime_error("clock failure");
        return now;
    }
};

struct TestFileSystem : mg::test::MemoryFileSystem {
    bool ready = true;
    bool failPackageScan = false;
    unsigned initCalls = 0;

    bool init() override { ++initCalls; return ready; }
    bool listDirectories(const std::string& path, std::vector<std::string>& out) override {
        if (failPackageScan && path == "/session/packages") return false;
        return MemoryFileSystem::listDirectories(path, out);
    }
};

struct TestLogger final : mg::io::Logger {
    bool ready = true;
    bool throwOnInit = false;
    unsigned initCalls = 0;
    unsigned messages = 0;

    bool init() override {
        ++initCalls;
        if (throwOnInit) throw std::runtime_error("logger failure");
        return ready;
    }
    void _log(mg::io::LogLevel, const char*, const char*, va_list) override { ++messages; }
};

void checkStopped(mg::Runtime& runtime, TestClock& clock) {
    CHECK_FALSE(runtime.initialized());
    const auto calls = clock.calls;
    runtime.frame();
    CHECK(clock.calls == calls);
}

struct SessionProbe {
    mg::Runtime* runtime = nullptr;
    TestFileSystem* recordingDestination = nullptr;
    TestLogger* logger = nullptr;
    std::size_t initialCloseCalls = 0;
    int liveImages = 0;
    int releasedImages = 0;
    int providerDestructions = 0;
    int hidden = 0;
    bool hardwareAlive = true;
    bool orderCorrect = true;
    std::chrono::microseconds providerDelta{};
    std::chrono::microseconds screenDelta{};
};

class ProbedGraphics final : public TextGraphicsContext {
public:
    explicit ProbedGraphics(SessionProbe& probe) : probe_(probe) {}

    mg::images::Image createNativeImage(const mg::graphics::rgba*, int w, int h) override {
        ++probe_.liveImages;
        return {w, h, &probe_, [](void* data) {
            auto& probe = *static_cast<SessionProbe*>(data);
            --probe.liveImages;
            ++probe.releasedImages;
            probe.orderCorrect &= probe.hardwareAlive && !probe.runtime->initialized() &&
                probe.providerDestructions == 0 &&
                probe.recordingDestination->closeCalls > probe.initialCloseCalls;
        }};
    }
private:
    SessionProbe& probe_;
};

class ProbedProvider final : public mg::sensor::Provider {
public:
    ProbedProvider(mg::sensor::Manager& manager, SessionProbe& probe)
        : manager_(manager), probe_(probe), sensor_("rpm") {}

    ~ProbedProvider() override {
        ++probe_.providerDestructions;
        probe_.orderCorrect &= !probe_.runtime->initialized() && probe_.hardwareAlive &&
            probe_.liveImages == 0 && !manager_.findProvider(id()) && !manager_.findSensor(id(), sensor_.id());
        probe_.logger->log(mg::io::LogLevel::Info, "Lifecycle", "Provider released");
    }
    std::string_view id() const noexcept override { return "tracked"; }
    std::string_view name() const noexcept override { return "Tracked"; }
    std::string_view type() const noexcept override { return "tracked-type"; }
    void update(std::chrono::microseconds elapsed) noexcept override { probe_.providerDelta = elapsed; }
    std::size_t sensorCount() const noexcept override { return 1; }
    const mg::sensor::Sensor* sensorAt(std::size_t i) const noexcept override { return i == 0 ? &sensor_ : nullptr; }
    bool loadConfiguration(mg::json::Reader config) override {
        std::int64_t loaded = 0;
        (void)config.member("mode").read(loaded);
        mode = static_cast<int>(loaded);
        return config.isObject();
    }
    bool saveConfiguration(mg::json::Writer& writer) const override {
        return writer.writeObject([&](mg::json::ObjectWriter& object) { return object.write("mode", mode); });
    }
    int mode = 0;
private:
    mg::sensor::Manager& manager_;
    SessionProbe& probe_;
    mg::test::ObservedSensor sensor_;
};

class ProbedScreen final : public mg::Screen {
public:
    explicit ProbedScreen(SessionProbe& probe) : probe_(probe) {}
    void onHide(mg::context::Context&) noexcept override {
        ++probe_.hidden;
        probe_.orderCorrect &= !probe_.runtime->initialized() && probe_.hardwareAlive &&
            probe_.providerDestructions == 0 && probe_.recordingDestination->closeCalls > probe_.initialCloseCalls;
    }
    void update(mg::context::Context&, std::chrono::microseconds elapsed) override { probe_.screenDelta = elapsed; }
    void draw(mg::context::Context&, mg::graphics::Graphics&) override {}
private:
    SessionProbe& probe_;
};
}

TEST_CASE("all required runtime initialization failures leave a retryable stopped session") {
    TestFileSystem fs;
    TestClock clock;
    TestLogger logger;
    mg::Runtime runtime(fs, clock, {.dataRoot = "/session"}, &logger);
    checkStopped(runtime, clock);

    SUBCASE("logger initialization") { logger.ready = false; }
    SUBCASE("filesystem initialization") { fs.ready = false; }
    SUBCASE("settings document") { REQUIRE(fs.writeText("/session/settings.json", "{}")); }
    SUBCASE("sensor document") { REQUIRE(fs.writeText("/session/sensors.json", "{}")); }
    SUBCASE("control document") { REQUIRE(fs.writeText("/session/controls.json", "{}")); }
    SUBCASE("required package scan") {
        REQUIRE(fs.writeText("/session/packages/saved/manifest.json", R"({"name":"Saved","faces":[{"id":"main","name":"Main"}]})"));
        fs.failPackageScan = true;
    }

    CHECK_FALSE(runtime.init());
    checkStopped(runtime, clock);
    logger.ready = fs.ready = true;
    fs.failPackageScan = false;
    for (const auto* path : {"/session/settings.json", "/session/sensors.json", "/session/controls.json"})
        if (fs.exists(path)) REQUIRE(fs.remove(path));

    REQUIRE(runtime.init());
    CHECK(runtime.initialized());
    CHECK(runtime.contexts().count() == 0);
    CHECK(runtime.values().userCount() == 0);
    CHECK(runtime.unitPreferences().snapshot() == mg::UnitPreferences::Selection{});
    runtime.shutdown();
    checkStopped(runtime, clock);
}

#ifndef __EMSCRIPTEN__
TEST_CASE("runtime initialization exceptions clean the session before returning or propagating") {
    TestFileSystem fs;
    TestClock clock;
    TestLogger logger;
    mg::Runtime runtime(fs, clock, {.dataRoot = "/session"}, &logger);

    SUBCASE("allocation failure establishing timing") {
        clock.failure = TestClock::Failure::Allocation;
        CHECK_FALSE(runtime.init());
    }
    SUBCASE("unexpected timing exception after all managers were constructed") {
        clock.failure = TestClock::Failure::Unexpected;
        CHECK_THROWS_AS((void)runtime.init(), std::runtime_error);
    }
    SUBCASE("unexpected logger initialization exception") {
        logger.throwOnInit = true;
        CHECK_THROWS_AS((void)runtime.init(), std::runtime_error);
    }
    checkStopped(runtime, clock);
    clock.failure = TestClock::Failure::None;
    logger.throwOnInit = false;
    REQUIRE(runtime.init());
    CHECK(runtime.contexts().count() == 0);
    runtime.shutdown();
}
#endif

TEST_CASE("complete runtime session releases recordings and screens before providers and reloads only durable state") {
    TestFileSystem fs, recordingDestination;
    TestClock clock;
    TestLogger logger;
    SessionProbe probe;
    probe.recordingDestination = &recordingDestination;
    probe.logger = &logger;
    ProbedGraphics gaugeGraphics(probe), callbackGraphics(probe);
#if MG_BUILD_EDITOR
    ProbedGraphics editorGraphics(probe);
#endif
    std::vector<unsigned char> png;
    REQUIRE(lodepng::encode(png, std::vector<unsigned char>(16, 255), 2, 2) == 0);
    REQUIRE(fs.writeBytes("/assets/images/session.png", png.data(), png.size()));

    {
        mg::Runtime runtime(fs, clock, {.dataRoot = "/session", .recordingFileSystem = &recordingDestination}, &logger);
        probe.runtime = &runtime;
        REQUIRE(runtime.init());
        CHECK(recordingDestination.initCalls == 0);
        REQUIRE(recordingDestination.init());
        const auto chosenColor = mg::graphics::rgba(4, 5, 6, 255);
        {
            auto& sensors = runtime.sensors();
            REQUIRE(sensors.defineUserValue({"durable", "Durable", "percentage", 0, 100}).ok);
            auto provider = std::make_unique<ProbedProvider>(sensors, probe);
            provider->mode = 23;
            REQUIRE(sensors.registerProvider(std::move(provider)));
            const auto stored = mg::json::parse(R"({"mode":23})");
            REQUIRE(sensors.configureProvider("tracked", stored.root()).ok);
            REQUIRE(sensors.save());
            REQUIRE(sensors.defineUserValue({"transient", "Transient", "percentage", 0, 100}).ok);
            REQUIRE(runtime.values().set(runtime.values().resolve("durable"), 77));
            REQUIRE(runtime.values().set(mg::BuiltInValue::engineRPM, 3456));

            REQUIRE(runtime.packages().importPackage(R"({"name":"Saved","faces":[{"name":"Main","face":{}}]})").ok);
            runtime.settings().setActiveFace("saved", "main");
            REQUIRE(runtime.setUserColor(0, chosenColor)); // Persist both settings.
            runtime.settings().setActiveFace("unsaved", "temporary");
            REQUIRE(runtime.settings().setUserColor(0, {9, 9, 9, 255}));
            auto preferences = runtime.unitPreferences().snapshot();
            const auto types = mg::UnitType::all();
            for (std::size_t i = 0; i < types.size(); ++i) if (types[i] == &mg::temperature) preferences[i] = 1;
            REQUIRE(runtime.unitPreferences().apply(preferences));

            if constexpr (mg::control::Manager::MaxPorts > 0) {
                REQUIRE(runtime.controls().bind(0, mg::control::Action::Next));
                REQUIRE(runtime.controls().save());
                REQUIRE(runtime.controls().unbind(0));
            }

            const auto gauge = runtime.contexts().add(gaugeGraphics);
            const auto callback = runtime.contexts().add(callbackGraphics);
            REQUIRE(runtime.navigation().showGauge(gauge, std::string(R"({"children":[{"type":"image","path":"session.png"}]})")));
            REQUIRE(runtime.contexts().setScreen(callback, std::make_unique<ProbedScreen>(probe)));
#if MG_BUILD_EDITOR
            const auto editor = runtime.editors().create();
            std::string data(mg::io::base64EncodedSize(png.size()) + 1, '\0');
            std::size_t written = 0;
            REQUIRE(mg::io::base64Encode(png.data(), png.size(), data.data(), data.size(), written));
            data.resize(written);
            REQUIRE(runtime.editors().setAsset(editor, "session-editor.png", "image/png", data).ok);
            REQUIRE(runtime.editors().createFace(editor, R"({"children":[{"type":"image","path":"session-editor.png"}]})").ok);
            const auto face = runtime.editors().faceAt(editor, 0);
            REQUIRE(runtime.editors().copyFace(editor, face).ok);
            const auto preview = runtime.contexts().add(editorGraphics);
            REQUIRE(runtime.navigation().showEditor(preview, editor, face));
            CHECK(probe.liveImages == 2);
#else
            CHECK(probe.liveImages == 1);
#endif

            constexpr mg::RecordingManager::Channel channel[] = {{"rpm", "rpm", 0, 8000}};
            const mg::RecordingManager::Sample sample[] = {{0us, 0, 1234}};
            REQUIRE(runtime.recordings().start(channel) == mg::RecordingManager::Error::None);
            REQUIRE(runtime.recordings().appendSamples(sample) == mg::RecordingManager::Error::None);
            REQUIRE(runtime.recordings().stop(100ms) == mg::RecordingManager::Error::None);
            REQUIRE(runtime.recordings().start(channel) == mg::RecordingManager::Error::None);
            REQUIRE(runtime.recordings().appendSamples(sample) == mg::RecordingManager::Error::None);
            probe.initialCloseCalls = recordingDestination.closeCalls;

            clock.now += 13ms;
            const auto contextCount = runtime.contexts().count();
            REQUIRE(runtime.init()); // Do not reset timing, state or borrowers.
            CHECK(runtime.contexts().count() == contextCount);
            CHECK(fs.initCalls == 1);
            CHECK(logger.initCalls == 1);
            CHECK(runtime.values().value(mg::BuiltInValue::engineRPM) == 3456);
            CHECK(runtime.recordings().status().recording);
            runtime.frame();
            CHECK(probe.providerDelta == 13ms);
            CHECK(probe.screenDelta == 13ms);
        }

        const int expectedImages = probe.liveImages;
        runtime.shutdown();
        runtime.shutdown();
        checkStopped(runtime, clock);
        CHECK(probe.releasedImages == expectedImages);
        CHECK(probe.hidden == 1);
        CHECK(probe.providerDestructions == 1);
        CHECK(probe.orderCorrect);
        CHECK(probe.liveImages == 0);
        CHECK(recordingDestination.closeCalls == probe.initialCloseCalls + 1);

        mg::SavedRecordingBlock scratch{};
        for (const auto* path : {"/recordings/recording_000001.mgr", "/recordings/recording_000002.mgr"}) {
            auto file = recordingDestination.open(path, mg::io::FileMode::Read);
            REQUIRE(file);
            mg::SavedSamples page;
            REQUIRE(mg::readSavedSamples(*file, 0, page, scratch) == mg::SavedSamplesResult::Ok);
            REQUIRE(page.samples.size() == 1);
            if (std::string_view(path).ends_with("000001.mgr")) {
                CHECK(page.finalized);
                CHECK(page.durationUs == 100000);
            } else {
                CHECK_FALSE(page.finalized);
            }
        }

        clock.now += 5s;
        REQUIRE(runtime.init());
        CHECK(fs.initCalls == 2);
        CHECK(logger.initCalls == 2);
        CHECK(recordingDestination.initCalls == 1);
        CHECK(runtime.contexts().count() == 0);
        CHECK_FALSE(runtime.recordings().status().recording);
        CHECK(runtime.values().value(mg::BuiltInValue::engineRPM) == runtime.values().minimum(mg::ValueRegistry::handle(mg::BuiltInValue::engineRPM)));
        REQUIRE(runtime.values().resolve("durable").valid());
        CHECK_FALSE(runtime.values().available(runtime.values().resolve("durable")));
        CHECK_FALSE(runtime.values().resolve("transient").valid());
        CHECK(runtime.unitPreferences().snapshot() == mg::UnitPreferences::Selection{});
        CHECK(runtime.userColor(0).toHex() == chosenColor.toHex());
        REQUIRE(runtime.settings().activeFace());
        CHECK(runtime.settings().activeFace()->packageId == "saved");
        CHECK(runtime.settings().activeFace()->faceId == "main");
        CHECK_FALSE(runtime.sensors().findProvider("tracked"));
        CHECK_FALSE(runtime.sensors().findSensor("tracked", "rpm"));
        if constexpr (mg::control::Manager::MaxPorts > 0) {
            std::vector<mg::control::Binding> bindings;
            runtime.controls().listBindings(bindings);
            REQUIRE(bindings.size() == 1);
            CHECK(bindings[0].action == mg::control::Action::Next);
        }
#if MG_BUILD_EDITOR
        CHECK(runtime.editors().clipboardKind() == mg::editor::ClipboardState::Kind::Empty);
        const auto freshEditor = runtime.editors().create();
        CHECK(runtime.editors().faceCount(freshEditor) == 0);
#endif
        auto provider = std::make_unique<ProbedProvider>(runtime.sensors(), probe);
        const auto* view = provider.get();
        REQUIRE(runtime.sensors().registerProvider(std::move(provider)));
        CHECK(view->mode == 23);
        const auto registered = runtime.contexts().add(gaugeGraphics);
        REQUIRE(runtime.navigation().showGauge(registered, "saved", "main"));
        clock.now += 7ms;
        runtime.frame();
        CHECK(probe.providerDelta == 7ms);
    }
    CHECK(probe.providerDestructions == 2);
    CHECK(probe.orderCorrect);
    CHECK(probe.liveImages == 0);
    CHECK(logger.messages > 0);
}
