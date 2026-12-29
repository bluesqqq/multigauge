#pragma once

#include <multigauge/sensor/Manager.h>
#include <multigauge/value/UnitType.h>

#include <memory>
#include <string_view>

namespace mg::test {

struct ProviderProbe {
    unsigned destructions = 0;
    bool dependencyAlive = true;
    bool destroyedWithDependency = true;
    bool unindexedBeforeDestruction = true;
};

class ObservedSensor final : public sensor::Sensor {
public:
    explicit ObservedSensor(std::string_view id) : id_(id) {}
    std::string_view id() const noexcept override { return id_; }
    std::string_view name() const noexcept override { return id_; }
    const UnitType* unit() const noexcept override { return &revolutions; }
    sensor::Range nativeRange() const noexcept override { return {0.0F, 8000.0F}; }
    sensor::Reading reading() const noexcept override { return {1000.0F, sensor::Status::Available}; }

private:
    std::string_view id_;
};

class ObservedProvider final : public sensor::Provider {
public:
    static constexpr std::string_view Type = "observed-provider-type";

    // Fixture identifiers are string literals that outlive the provider.
    ObservedProvider(sensor::Manager& manager, ProviderProbe& probe,
                     std::string_view id, std::string_view sensorId,
                     std::string_view type = Type)
        : manager_(manager), probe_(probe), id_(id), type_(type), sensor_(sensorId) {}

    ~ObservedProvider() override {
        ++probe_.destructions;
        probe_.destroyedWithDependency &= probe_.dependencyAlive;
        probe_.unindexedBeforeDestruction &=
            manager_.findProvider(id_) != this &&
            manager_.findSensor(id_, sensor_.id()) != &sensor_;
    }

    std::string_view id() const noexcept override { return id_; }
    std::string_view name() const noexcept override { return id_; }
    std::string_view type() const noexcept override { return type_; }
    void update(std::chrono::microseconds) noexcept override {}
    std::size_t sensorCount() const noexcept override { return 1; }
    const sensor::Sensor* sensorAt(std::size_t index) const noexcept override {
        return index == 0 ? &sensor_ : nullptr;
    }

    bool loadConfiguration(json::Reader config) override {
        if (rejectConfiguration || !config.isObject()) return false;
        if (allocateOnLoad) scratch_ = std::make_unique<unsigned>(1);
        std::int64_t value = 0;
        (void)config.member("mode").read(value);
        mode = static_cast<int>(value);
        return true;
    }

    bool saveConfiguration(json::Writer& writer) const override {
        return writer.writeObject([&](json::ObjectWriter& object) { return object.write("mode", mode); });
    }

    bool rejectConfiguration = false;
    bool allocateOnLoad = false;
    int mode = 0;

private:
    sensor::Manager& manager_;
    ProviderProbe& probe_;
    std::string_view id_;
    std::string_view type_;
    ObservedSensor sensor_;
    std::unique_ptr<unsigned> scratch_;
};

} // namespace mg::test
