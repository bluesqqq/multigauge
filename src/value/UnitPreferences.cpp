#include <multigauge/value/UnitPreferences.h>
#include <atomic>
#include <cassert>
namespace mg {
namespace { std::array<std::atomic<UnitIndex>, UnitPreferences::Count> units{}; }
UnitPreferences::Selection UnitPreferences::snapshot() noexcept {
    Selection selected{}; for (std::size_t i = 0; i < selected.size(); ++i) selected[i] = units[i].load(std::memory_order_relaxed); return selected;
}
bool UnitPreferences::apply(const Selection& selected) noexcept {
    const auto types = UnitType::all();
    if (types.size() != selected.size()) return false;
    for (std::size_t i = 0; i < types.size(); ++i) if (!types[i]->unit(selected[i])) return false;
    for (std::size_t i = 0; i < types.size(); ++i) units[i].store(selected[i], std::memory_order_relaxed);
    return true;
}
UnitIndex UnitPreferences::get(const UnitType* type) noexcept {
    const auto types = UnitType::all();
    for (std::size_t i = 0; i < types.size() && i < units.size(); ++i) if (types[i] == type) return units[i].load(std::memory_order_relaxed);
    return BASE_UNIT;
}
}
