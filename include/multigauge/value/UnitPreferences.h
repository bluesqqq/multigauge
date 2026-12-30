#pragma once
#include <multigauge/value/UnitType.h>
#include <array>
namespace mg {
// Runtime-owned display defaults for the built-in unit types. Tables, unit indices and stored
// measurements remain immutable. Unregistered unit types default to BASE_UNIT.
class UnitPreferences {
public:
    static constexpr std::size_t Count = 10;
    using Selection = std::array<UnitIndex, Count>;
    /// @brief Snapshot display defaults in UnitType::all() order (not a file format).
    Selection snapshot() const noexcept { return units_; }
    /// @brief Validates all indices before publishing. Call between render frames.
    /// Reads and mutation are allocation-free and single-owner.
    bool apply(const Selection&) noexcept;
    UnitIndex get(const UnitType*) const noexcept;
private:
    Selection units_{};
};
}
