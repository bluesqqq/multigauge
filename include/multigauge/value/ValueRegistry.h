#pragma once

#include <multigauge/value/UnitType.h>
#include <multigauge/value/ValueHandle.h>
#include <multigauge/value/ValueDefinition.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <etl/string.h>
#include <string_view>

namespace mg {

/* ----- BUILT-IN VALUES ----- */

/// Built-in value IDs.
enum class BuiltInValue : ValueHandle::Storage {
    notApplicable = 0,
    engineRPM,
    engineCoolantTemp,
    engineOilTemp,
    transmissionTemp,
    engineOilPressure,
    transmissionFluidPressure,
    fuelPressure,
    boostPressure,
    fuelLevel,
    distanceDriven,
    speed,
    verticalAcceleration,
    longitudinalAcceleration,
    lateralAcceleration,
    calculatedEngineLoad,
    throttlePosition,
    engineFuelRate,
    count
};

/* ----- VALUE REGISTRY ----- */

/// Fixed-capacity registry for built-in and application-created measurements.
/// Each instance owns its measurements and user definitions. Access is single-owner.
/// Handles and borrowed user metadata belong to this instance only.
class ValueRegistry {
public:
    ValueRegistry() noexcept;
    ValueRegistry(const ValueRegistry&) = delete;
    ValueRegistry& operator=(const ValueRegistry&) = delete;

    /* ----- CONSTANTS ----- */

    static constexpr std::size_t MaxUserValues = 16;
    static constexpr std::size_t MaxUserIdLength = 31;
    static constexpr std::size_t MaxUserNameLength = 31;
    static constexpr std::size_t BuiltInCount =
        static_cast<std::size_t>(BuiltInValue::count);

    /* ----- HANDLE CREATION ----- */

    [[nodiscard]]
    static constexpr ValueHandle handle(BuiltInValue value) noexcept {
        return ValueHandle::builtIn(
            static_cast<ValueHandle::Storage>(value)
        );
    }

    /* ----- LOOKUP ----- */

    [[nodiscard]]
    ValueHandle resolve(std::string_view id) const noexcept;

    [[nodiscard]]
    bool exists(ValueHandle handle) const noexcept;

    /* ----- METADATA ----- */

    [[nodiscard]]
    std::string_view id(ValueHandle handle) const noexcept;

    [[nodiscard]]
    std::string_view name(ValueHandle handle) const noexcept;

    [[nodiscard]]
    const UnitType* unit(ValueHandle handle) const noexcept;

    [[nodiscard]]
    Measurement minimum(ValueHandle handle) const noexcept;

    [[nodiscard]]
    Measurement maximum(ValueHandle handle) const noexcept;

    [[nodiscard]]
    static const ValueDefinition* definition(
        BuiltInValue value
    ) noexcept;

    /* ----- VALUE ACCESS ----- */

    [[nodiscard]]
    Measurement value(ValueHandle handle) const noexcept;

    [[nodiscard]]
    Measurement value(BuiltInValue value) const noexcept;

    [[nodiscard]]
    bool available(ValueHandle handle) const noexcept;

    /* ----- VALUE MUTATION ----- */

    [[nodiscard]]
    bool set(
        ValueHandle handle,
        Measurement value
    ) noexcept;

    [[nodiscard]]
    bool set(
        BuiltInValue builtIn,
        Measurement measurement
    ) noexcept;

    [[nodiscard]]
    bool invalidate(ValueHandle handle) noexcept;

    [[nodiscard]]
    bool invalidate(BuiltInValue value) noexcept;

    /* ----- USER VALUE MANAGEMENT ----- */

    /// Adds a standalone user value. The UnitType must outlive the registry entry.
    /// For Runtime-associated persisted definitions use sensor::Manager instead.
    [[nodiscard]]
    ValueHandle add(
        std::string_view id,
        std::string_view name,
        const UnitType& unit,
        Measurement minimum,
        Measurement maximum
    ) noexcept;

    [[nodiscard]]
    bool remove(ValueHandle handle) noexcept;

    [[nodiscard]]
    bool remove(std::string_view id) noexcept;

    void clearUsers() noexcept;

    /// Changes when user definitions are added or removed, never for readings.
    /// Caches of resolved bindings can compare this token before reuse.
    [[nodiscard]] std::uint64_t definitionRevision() const noexcept;

    /* ----- CAPACITY QUERIES ----- */

    [[nodiscard]]
    static constexpr std::size_t builtInCount() noexcept {
        return BuiltInCount;
    }

    [[nodiscard]]
    std::size_t userCount() const noexcept;

    [[nodiscard]]
    std::size_t size() const noexcept;

    [[nodiscard]]
    bool full() const noexcept;

    /* ----- ITERATION ----- */

    template<typename Callback>
    static void forEachBuiltIn(Callback&& callback) {
        for (std::size_t index = 0; index < BuiltInCount; ++index) {
            callback(
                ValueHandle::builtIn(
                    static_cast<ValueHandle::Storage>(index)
                )
            );
        }
    }

    template<typename Callback>
    void forEachUser(Callback&& callback) const {
        for (std::size_t slot = 0; slot < MaxUserValues; ++slot) {
            const ValueHandle current = userHandleAt(slot);

            if (current.valid()) {
                callback(current);
            }
        }
    }

    template<typename Callback>
    void forEach(Callback&& callback) const {
        forEachBuiltIn(callback);
        forEachUser(callback);
    }

private:
    struct UserValue {
        etl::string<MaxUserIdLength> id;
        etl::string<MaxUserNameLength> name;
        const UnitType* unit = nullptr;
        Measurement minimum = 0.0F;
        Measurement maximum = 0.0F;
        Measurement measurement = std::numeric_limits<Measurement>::quiet_NaN();
        std::uint16_t generation = 0;
        bool occupied = false;
    };

    std::array<Measurement, BuiltInCount> builtInMeasurements{};
    std::array<UserValue, MaxUserValues> userValues{};
    std::size_t userValueCount = 0;
    std::uint64_t definitionsRevision = 0;

    const UserValue* findUser(ValueHandle handle) const noexcept;
    UserValue* findUser(ValueHandle handle) noexcept;
    const Measurement* measurement(ValueHandle handle) const noexcept;
    Measurement* measurement(ValueHandle handle) noexcept;
    static void clearUser(UserValue& value) noexcept;

    /* ----- INTERNAL HELPERS ----- */

    [[nodiscard]]
    ValueHandle userHandleAt(std::size_t slot) const noexcept;
};

} // namespace mg
