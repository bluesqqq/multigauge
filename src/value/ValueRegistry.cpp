#include <multigauge/value/ValueRegistry.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>

namespace mg {
namespace {

constexpr Measurement unavailable = std::numeric_limits<Measurement>::quiet_NaN();

const std::array<ValueDefinition, ValueRegistry::BuiltInCount> builtInDefinitions{{
    {"n/a",                       "n/a",                         &percentage,    0.0F,   100.0F},
    {"engineRPM",                 "RPM",                         &revolutions,   0.0F,  8000.0F},
    {"engineCoolantTemp",         "Coolant Temp",                &temperature,  -40.0F,  120.0F},
    {"engineOilTemp",             "Oil Temp",                    &temperature,  -40.0F,  120.0F},
    {"transmissionTemp",          "Transmission Temp",           &temperature,  -40.0F,  120.0F},
    {"engineOilPressure",         "Oil Pressure",                &pressure,      0.0F,   100.0F},
    {"transmissionFluidPressure", "Transmission Fluid Pressure", &pressure,      0.0F,   100.0F},
    {"fuelPressure",              "Fuel Pressure",               &pressure,      0.0F,   100.0F},
    {"boostPressure",             "Boost Pressure",              &pressure,      0.0F,   100.0F},
    {"fuelLevel",                 "Fuel Level",                  &volume,        0.0F,    12.0F},
    {"distanceDriven",            "Distance Driven",             &distance,      0.0F, 999999.0F},
    {"speed",                     "Speed",                       &velocity,      0.0F,   160.0F},
    {"verticalAcceleration",      "Vertical Accel",              &acceleration, -4.0F,     4.0F},
    {"longitudinalAcceleration",  "Longitudinal Accel",          &acceleration, -4.0F,     4.0F},
    {"lateralAcceleration",       "Lateral Accel",               &acceleration, -4.0F,     4.0F},
    {"calculatedEngineLoad",      "Engine Load",                 &percentage,    0.0F,   100.0F},
    {"throttlePosition",          "Throttle Position",           &percentage,    0.0F,   100.0F},
    {"engineFuelRate",            "Engine Fuel Rate",            &volumePerTime, 0.0F,  3212.75F},
}};

bool isBuiltIn(ValueHandle handle) noexcept {
    return handle.isBuiltIn() && handle.builtInId() < ValueRegistry::BuiltInCount;
}

std::string_view stringView(const auto& value) noexcept {
    return {value.data(), value.size()};
}

}

ValueRegistry::ValueRegistry() noexcept {
    for (std::size_t i = 0; i < builtInMeasurements.size(); ++i)
        builtInMeasurements[i] = builtInDefinitions[i].minimum;
}

const ValueRegistry::UserValue* ValueRegistry::findUser(ValueHandle handle) const noexcept {
    if (!handle.isUser() || handle.userSlot() >= userValues.size()) {
        return nullptr;
    }

    const UserValue& value = userValues[handle.userSlot()];
    return value.occupied && value.generation == handle.userGeneration() ? &value : nullptr;
}

const Measurement* ValueRegistry::measurement(ValueHandle handle) const noexcept {
    if (isBuiltIn(handle)) {
        return &builtInMeasurements[handle.builtInId()];
    }

    const UserValue* user = findUser(handle);
    return user ? &user->measurement : nullptr;
}

void ValueRegistry::clearUser(UserValue& value) noexcept {
    value.id.clear();
    value.name.clear();
    value.unit = nullptr;
    value.minimum = value.maximum = 0.0F;
    value.measurement = unavailable;
    value.occupied = false;
    value.generation = static_cast<std::uint16_t>((value.generation + 1U) & 0x07FFU);
}

ValueRegistry::UserValue* ValueRegistry::findUser(ValueHandle handle) noexcept {
    return const_cast<UserValue*>(std::as_const(*this).findUser(handle));
}

Measurement* ValueRegistry::measurement(ValueHandle handle) noexcept {
    return const_cast<Measurement*>(std::as_const(*this).measurement(handle));
}

ValueHandle ValueRegistry::resolve(std::string_view valueId) const noexcept {
    if (valueId.empty()) {
        return ValueHandle::invalid();
    }

    for (std::size_t i = 0; i < BuiltInCount; ++i) {
        if (builtInDefinitions[i].id == valueId) {
            return ValueHandle::builtIn(static_cast<ValueHandle::Storage>(i));
        }
    }

    for (std::size_t i = 0; i < userValues.size(); ++i) {
        if (userValues[i].occupied && stringView(userValues[i].id) == valueId) {
            return ValueHandle::user(static_cast<std::uint8_t>(i), userValues[i].generation);
        }
    }

    return ValueHandle::invalid();
}

bool ValueRegistry::exists(ValueHandle handle) const noexcept {
    return isBuiltIn(handle) || findUser(handle) != nullptr;
}

std::string_view ValueRegistry::id(ValueHandle handle) const noexcept {
    if (isBuiltIn(handle)) {
        return builtInDefinitions[handle.builtInId()].id;
    }

    const UserValue* user = findUser(handle);
    return user ? stringView(user->id) : std::string_view{};
}

std::string_view ValueRegistry::name(ValueHandle handle) const noexcept {
    if (isBuiltIn(handle)) {
        return builtInDefinitions[handle.builtInId()].name;
    }

    const UserValue* user = findUser(handle);
    return user ? stringView(user->name) : std::string_view{};
}

const UnitType* ValueRegistry::unit(ValueHandle handle) const noexcept {
    if (isBuiltIn(handle)) {
        return builtInDefinitions[handle.builtInId()].unit;
    }

    const UserValue* user = findUser(handle);
    return user ? user->unit : nullptr;
}

Measurement ValueRegistry::minimum(ValueHandle handle) const noexcept {
    if (isBuiltIn(handle)) {
        return builtInDefinitions[handle.builtInId()].minimum;
    }

    const UserValue* user = findUser(handle);
    return user ? user->minimum : 0.0F;
}

Measurement ValueRegistry::maximum(ValueHandle handle) const noexcept {
    if (isBuiltIn(handle)) {
        return builtInDefinitions[handle.builtInId()].maximum;
    }

    const UserValue* user = findUser(handle);
    return user ? user->maximum : 1.0F;
}

Measurement ValueRegistry::value(ValueHandle handle) const noexcept {
    const Measurement* v = measurement(handle);
    return v ? *v : unavailable;
}

Measurement ValueRegistry::value(BuiltInValue value) const noexcept {
    return ValueRegistry::value(handle(value));
}

bool ValueRegistry::available(ValueHandle handle) const noexcept {
    const Measurement* v = measurement(handle);
    return v && !std::isnan(*v);
}

bool ValueRegistry::set(ValueHandle handle, Measurement newValue) noexcept {
    Measurement* destination = measurement(handle);
    if (!destination) {
        return false;
    }

    *destination = std::clamp(newValue, minimum(handle), maximum(handle));
    return true;
}

bool ValueRegistry::set(BuiltInValue value, Measurement newValue) noexcept {
    return set(handle(value), newValue);
}

bool ValueRegistry::invalidate(ValueHandle handle) noexcept {
    Measurement* destination = measurement(handle);
    if (!destination) {
        return false;
    }

    *destination = unavailable;
    return true;
}

bool ValueRegistry::invalidate(BuiltInValue value) noexcept {
    return invalidate(handle(value));
}

const ValueDefinition* ValueRegistry::definition(BuiltInValue value) noexcept {
    const auto index = static_cast<std::size_t>(value);
    return index < BuiltInCount ? &builtInDefinitions[index] : nullptr;
}

ValueHandle ValueRegistry::add(std::string_view valueId, std::string_view valueName, const UnitType& valueUnit, Measurement minimumValue, Measurement maximumValue) noexcept {
    if (valueId.empty() || valueId.size() > MaxUserIdLength || valueName.size() > MaxUserNameLength ||
        minimumValue > maximumValue || full() || resolve(valueId).valid()) {
        return ValueHandle::invalid();
    }

    for (std::size_t i = 0; i < userValues.size(); ++i) {
        if (!userValues[i].occupied) {
            UserValue& user = userValues[i];
            user.id.assign(valueId.data(), valueId.size());
            user.name.assign(valueName.data(), valueName.size());
            user.unit = &valueUnit;
            user.minimum = minimumValue;
            user.maximum = maximumValue;
            user.measurement = unavailable;
            user.occupied = true;
            ++userValueCount;
            ++definitionsRevision;
            return ValueHandle::user(static_cast<std::uint8_t>(i), user.generation);
        }
    }

    return ValueHandle::invalid();
}

bool ValueRegistry::remove(ValueHandle handle) noexcept {
    UserValue* user = findUser(handle);
    if (!user) {
        return false;
    }

    clearUser(*user);
    --userValueCount;
    ++definitionsRevision;
    return true;
}

bool ValueRegistry::remove(std::string_view valueId) noexcept {
    return remove(resolve(valueId));
}

void ValueRegistry::clearUsers() noexcept {
    if (userValueCount) ++definitionsRevision;
    for (UserValue& user : userValues) {
        if (user.occupied) {
            clearUser(user);
        }
    }

    userValueCount = 0;
}

std::uint64_t ValueRegistry::definitionRevision() const noexcept { return definitionsRevision; }

std::size_t ValueRegistry::userCount() const noexcept {
    return userValueCount;
}

std::size_t ValueRegistry::size() const noexcept {
    return BuiltInCount + userValueCount;
}

bool ValueRegistry::full() const noexcept {
    return userValueCount >= MaxUserValues;
}

ValueHandle ValueRegistry::userHandleAt(std::size_t slot) const noexcept {
    if (slot >= userValues.size() || !userValues[slot].occupied) {
        return ValueHandle::invalid();
    }

    return ValueHandle::user(static_cast<std::uint8_t>(slot), userValues[slot].generation);
}

} // namespace mg
