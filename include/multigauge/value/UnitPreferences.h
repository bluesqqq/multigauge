#pragma once
#include <multigauge/value/UnitType.h>
#include <array>
namespace mg {
// Display defaults for the built-in registry. Tables, unit indices and stored
// measurements remain immutable. Unregistered unit types default to BASE_UNIT.
class UnitPreferences {
public:
    static constexpr std::size_t Count = 10;
    using Selection = std::array<UnitIndex, Count>;
    /// @brief Snapshot display defaults in UnitType::all() order (not a file format).
    static Selection snapshot() noexcept;
    /// @brief Validates all indices before publishing. Call between render frames.
    /// Reads are allocation-free and atomic per group; mutation is single-owner.
    static bool apply(const Selection&) noexcept;
    static UnitIndex get(const UnitType*) noexcept;
};
}
