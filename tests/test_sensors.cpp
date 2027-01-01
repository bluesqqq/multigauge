#include <doctest/doctest.h>

#include "MemoryFileSystem.h"
#include "ProviderLifetimeFixture.h"
#include <multigauge/Runtime.h>
#include <multigauge/sensor/Manager.h>
#include <multigauge/value/ValueRegistry.h>

#include <map>
#include <memory>
#include <set>
#include <vector>

namespace {

using mg::test::MemoryFileSystem;

class FakeSensor final : public mg::sensor::Sensor {
public:
    std::string_view id() const noexcept override { return "rpm"; }
    std::string_view name() const noexcept override { return "Engine RPM"; }
    const mg::UnitType* unit() const noexcept override { return &mg::revolutions; }
    mg::sensor::Range nativeRange() const noexcept override { return {0.0F, 10000.0F}; }
    mg::sensor::Reading reading() const noexcept override { return reading_; }
    mg::sensor::Reading reading_{4000.0F, mg::sensor::Status::Available};
};

class FakeProvider final : public mg::sensor::Provider {
public:
    explicit FakeProvider(int* destructionCount = nullptr) : destructionCount(destructionCount) {}
    ~FakeProvider() override { if (destructionCount) ++*destructionCount; }

    std::string_view id() const noexcept override { return "aux-main"; }
    std::string_view name() const noexcept override { return "Auxiliary"; }
    std::string_view type() const noexcept override { return "aux"; }
    void update(std::chrono::microseconds) noexcept override { ++updates; }
    std::size_t sensorCount() const noexcept override { return 1; }
    const mg::sensor::Sensor* sensorAt(std::size_t index) const noexcept override { return index == 0 ? &sensor : nullptr; }
    bool loadConfiguration(mg::json::Reader config) override {
        std::int64_t mode = 0;
        if (!config.isObject()) return false;
        (void)config.member("mode").read(mode);
        if (mode < 0) return false;
        loadedMode = static_cast<int>(mode); return true;
    }
    bool saveConfiguration(mg::json::Writer& writer) const override {
        return writer.writeObject([&](mg::json::ObjectWriter& object) { return object.write("mode", loadedMode); });
    }
    FakeSensor sensor;
    int updates = 0;
    int loadedMode = 0;
    int* destructionCount = nullptr;
};

TEST_CASE("sensor registry borrows providers and maintains its index") {
    mg::sensor::Registry registry;
    FakeProvider provider;
    FakeProvider duplicate;

    REQUIRE(registry.registerProvider(provider));
    CHECK_FALSE(registry.registerProvider(provider));
    CHECK_FALSE(registry.registerProvider(duplicate));
    CHECK(registry.providerCount() == 1);
    CHECK(registry.sensorCount() == 1);
    CHECK(registry.providerAt(0) == &provider);
    CHECK(registry.sensorAt(0) == &provider.sensor);
    CHECK(registry.findProvider("aux-main") == &provider);
    CHECK(registry.findSensor("rpm") == &provider.sensor);
    REQUIRE(registry.refreshProvider(provider));

    registry.update(std::chrono::milliseconds(16));
    CHECK(provider.updates == 1);

    REQUIRE(registry.unregisterProvider("aux-main"));
    CHECK(registry.providerCount() == 0);
    CHECK(registry.sensorCount() == 0);
    CHECK(registry.findProvider("aux-main") == nullptr);
    CHECK_FALSE(registry.unregisterProvider("aux-main"));
}

TEST_CASE("sensor manager persists provider configuration and resolves bindings") {
    mg::ValueRegistry valueRegistry;
    MemoryFileSystem fs;
    mg::sensor::Manager manager(fs, "/telemetry", valueRegistry);
    REQUIRE(manager.load());

    auto provider = std::make_unique<FakeProvider>();
    FakeProvider* providerView = provider.get();
    REQUIRE(manager.registerProvider(std::move(provider)));
    CHECK_FALSE(manager.load());
    const auto config = mg::json::parse(R"({"mode":7})");
    REQUIRE(config.valid());
    REQUIRE(manager.configureProvider("aux-main", config.root()).ok);
    CHECK(providerView->loadedMode == 7);
    const auto invalidConfig = mg::json::parse(R"({"mode":-1})");
    REQUIRE(invalidConfig.valid());
    CHECK_FALSE(manager.configureProvider("aux-main", invalidConfig.root()).ok);
    CHECK(manager.findProvider("aux-main") == providerView);
    CHECK(providerView->loadedMode == 7);

    REQUIRE(manager.defineUserValue({"customRPM", "Custom RPM", "revolutions", 0.0F, 10000.0F}).ok);
    REQUIRE(manager.upsertBinding({"aux-rpm", "aux-main", "rpm", "customRPM", true, 10, std::chrono::milliseconds(100)}).ok);
    CHECK_FALSE(manager.removeUserValue("customRPM"));

    manager.update(std::chrono::milliseconds(16), std::chrono::microseconds{});
    CHECK(providerView->updates == 1);
    CHECK(valueRegistry.value(valueRegistry.resolve("customRPM")) == doctest::Approx(4000.0F));

    providerView->sensor.reading_.status = mg::sensor::Status::Unavailable;
    manager.update(std::chrono::milliseconds(16), std::chrono::milliseconds(101));
    CHECK_FALSE(valueRegistry.available(valueRegistry.resolve("customRPM")));
    REQUIRE(manager.save());

    mg::ValueRegistry restoredValues;
    mg::sensor::Manager restoredManager(fs, "/telemetry", restoredValues);
    REQUIRE(restoredManager.load());
    std::vector<mg::sensor::UserValueConfig> values;
    REQUIRE(restoredManager.listUserValues(values));
    CHECK(values.size() == 1);
    auto restored = std::make_unique<FakeProvider>();
    FakeProvider* restoredView = restored.get();
    REQUIRE(restoredManager.registerProvider(std::move(restored)));
    CHECK(restoredView->loadedMode == 7);
}

TEST_CASE("sensor manager owns registered provider lifetimes") {
    mg::ValueRegistry valueRegistry;
    MemoryFileSystem fs;
    mg::sensor::Manager manager(fs, "/telemetry", valueRegistry);
    REQUIRE(manager.load());

    int destructionCount = 0;
    REQUIRE(manager.registerProvider(std::make_unique<FakeProvider>(&destructionCount)));
    REQUIRE(manager.unregisterProvider("aux-main"));
    CHECK(destructionCount == 1);
    CHECK(manager.findProvider("aux-main") == nullptr);
}

TEST_CASE("failed registration consumes candidates and preserves existing provider definitions") {
    mg::ValueRegistry valueRegistry;
    MemoryFileSystem fs;
    mg::test::ProviderProbe first, rejected;
    mg::sensor::Manager manager(fs, "/telemetry", valueRegistry);
    REQUIRE(manager.load());
    auto original = std::make_unique<mg::test::ObservedProvider>(manager, first, "first", "rpm");
    const auto* originalView = original.get();
    REQUIRE(manager.registerProvider(std::move(original)));
    const auto config = mg::json::parse(R"({"mode":7})");
    REQUIRE(manager.configureProvider("first", config.root()).ok);
    REQUIRE(manager.save());
    const auto saved = fs.files.at("/telemetry/sensors.json");

    CHECK_FALSE(manager.registerProvider(std::make_unique<mg::test::ObservedProvider>(
        manager, rejected, "first", "other")));
    CHECK_FALSE(manager.registerProvider(std::make_unique<mg::test::ObservedProvider>(
        manager, rejected, "duplicate-sensor", "rpm")));
    auto badConfig = std::make_unique<mg::test::ObservedProvider>(
        manager, rejected, "rejected-config", "speed");
    badConfig->rejectConfiguration = true;
    CHECK_FALSE(manager.registerProvider(std::move(badConfig)));
    CHECK(rejected.destructions == 3);
    CHECK(rejected.unindexedBeforeDestruction);
    CHECK(first.destructions == 0);
    CHECK(manager.findProvider("first") == originalView);
    CHECK(manager.findSensor("first", "rpm") == originalView->sensorAt(0));
    CHECK_FALSE(manager.providerConfiguration("duplicate-sensor").ok);
    CHECK_FALSE(manager.providerConfiguration("rejected-config").ok);
    REQUIRE(manager.save());
    CHECK(fs.files.at("/telemetry/sensors.json") == saved);

    REQUIRE(manager.unregisterProvider("first"));
    CHECK(first.destructions == 1);
    CHECK(first.unindexedBeforeDestruction);
    CHECK(manager.findProvider("first") == nullptr);
    const auto kept = manager.providerConfiguration("first");
    std::int64_t mode = 0;
    REQUIRE(kept.ok);
    REQUIRE(kept.data.root().member("mode").read(mode));
    CHECK(mode == 7);

    CHECK_FALSE(manager.registerProvider(std::make_unique<mg::test::ObservedProvider>(
        manager, rejected, "first", "rpm", "different-type")));
    auto rejectedStored = std::make_unique<mg::test::ObservedProvider>(
        manager, rejected, "first", "rpm");
    rejectedStored->rejectConfiguration = true;
    CHECK_FALSE(manager.registerProvider(std::move(rejectedStored)));
    CHECK(rejected.destructions == 5);
    auto retry = std::make_unique<mg::test::ObservedProvider>(manager, first, "first", "rpm");
    const auto* retryView = retry.get();
    REQUIRE(manager.registerProvider(std::move(retry)));
    CHECK(retryView->mode == 7);
    manager.clearProviders();
    manager.clearProviders();
    CHECK(first.destructions == 2);
    CHECK(first.unindexedBeforeDestruction);
    CHECK(first.destroyedWithDependency);
    CHECK(manager.providerConfiguration("first").ok);
}

TEST_CASE("sensor manager destruction ends all borrowed indexes before providers") {
    mg::ValueRegistry valueRegistry;
    MemoryFileSystem fs;
    mg::test::ProviderProbe first, second;
    {
        mg::sensor::Manager manager(fs, "/telemetry", valueRegistry);
        REQUIRE(manager.load());
        REQUIRE(manager.registerProvider(std::make_unique<mg::test::ObservedProvider>(
            manager, first, "first", "rpm")));
        REQUIRE(manager.registerProvider(std::make_unique<mg::test::ObservedProvider>(
            manager, second, "second", "speed")));
        CHECK(first.destructions == 0);
        CHECK(second.destructions == 0);
    }
    first.dependencyAlive = second.dependencyAlive = false;
    CHECK(first.destructions == 1);
    CHECK(second.destructions == 1);
    CHECK(first.unindexedBeforeDestruction);
    CHECK(second.unindexedBeforeDestruction);
    CHECK(first.destroyedWithDependency);
    CHECK(second.destroyedWithDependency);
}

TEST_CASE("runtime shutdown releases registered providers and allows configuration reuse") {
    class Clock final : public mg::io::Time {
    public:
        std::chrono::microseconds elapsed() const override { return {}; }
    } clock;
    MemoryFileSystem fs;
    mg::test::ProviderProbe probe;
    {
        mg::Runtime runtime(fs, clock);
        REQUIRE(runtime.init());
        {
            auto& manager = runtime.sensors();
            REQUIRE(manager.registerProvider(std::make_unique<mg::test::ObservedProvider>(
                manager, probe, "first", "rpm")));
            const auto config = mg::json::parse(R"({"mode":23})");
            REQUIRE(manager.configureProvider("first", config.root()).ok);
            REQUIRE(manager.save());
        }
        runtime.shutdown();
        runtime.shutdown();
        CHECK(probe.destructions == 1);

        REQUIRE(runtime.init());
        auto& manager = runtime.sensors();
        CHECK(manager.findProvider("first") == nullptr);
        CHECK(manager.findSensor("first", "rpm") == nullptr);
        CHECK(manager.providerConfiguration("first").ok);

        auto restored = std::make_unique<mg::test::ObservedProvider>(manager, probe, "first", "rpm");
        const auto* view = restored.get();
        REQUIRE(manager.registerProvider(std::move(restored)));
        CHECK(view->mode == 23);
    }
    CHECK(probe.destructions == 2);
    CHECK(probe.unindexedBeforeDestruction);
    CHECK(probe.destroyedWithDependency);
}

TEST_CASE("sensor manager rejects malformed state without replacing current state") {
    mg::ValueRegistry valueRegistry;
    MemoryFileSystem fs;
    mg::sensor::Manager manager(fs, "/telemetry", valueRegistry);
    REQUIRE(manager.load());
    REQUIRE(manager.defineUserValue({"customRPM", "Custom RPM", "revolutions", 0.0F, 10000.0F}).ok);

    const std::string malformed = R"({"version":1,"userValues":[})";
    REQUIRE(fs.writeBytes("/telemetry/sensors.json", reinterpret_cast<const std::uint8_t*>(malformed.data()), malformed.size()));
    CHECK_FALSE(manager.load());

    std::vector<mg::sensor::UserValueConfig> values;
    REQUIRE(manager.listUserValues(values));
    REQUIRE(values.size() == 1);
    CHECK(values.front().id == "customRPM");
    valueRegistry.clearUsers();
}

} // namespace


TEST_CASE("Source sample metadata advances only on provider sequence changes") {
    mg::ValueRegistry valueRegistry;
    using namespace std::chrono_literals;
    MemoryFileSystem fs; mg::sensor::Manager manager(fs,"/telemetry", valueRegistry); REQUIRE(manager.load());
    auto provider=std::make_unique<FakeProvider>(); auto* source=provider.get(); REQUIRE(manager.registerProvider(std::move(provider)));
    REQUIRE(manager.upsertBinding({"metadata-rpm","aux-main","rpm","engineRPM",true,10,100ms}).ok);
    const auto value=mg::ValueRegistry::handle(mg::BuiltInValue::engineRPM);
    CHECK_FALSE(manager.sampleInfo(value).known);
    manager.update(1ms,1ms); const auto first=manager.sampleInfo(value); REQUIRE(first.known); CHECK(first.available); CHECK(first.sampledAt == 1ms);
    manager.update(40ms,41ms); CHECK(manager.sampleInfo(value).sampledAt == first.sampledAt);
    ++source->sensor.reading_.sequence; manager.update(1ms,42ms); CHECK(manager.sampleInfo(value).sampledAt == 42ms);
    source->sensor.reading_.status = mg::sensor::Status::Error; manager.update(1ms,43ms); CHECK_FALSE(manager.sampleInfo(value).available);
    manager.update(101ms,144ms); CHECK(manager.sampleInfo(value).known); CHECK_FALSE(manager.sampleInfo(value).available);
    CHECK(manager.sampleInfo(value).sampledAt == 42ms);
    source->sensor.reading_.status = mg::sensor::Status::Available; ++source->sensor.reading_.sequence;
    manager.update(1ms,145ms); CHECK(manager.sampleInfo(value).available); CHECK(manager.sampleInfo(value).sampledAt == 145ms);
}
