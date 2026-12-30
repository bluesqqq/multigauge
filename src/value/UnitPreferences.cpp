#include <multigauge/value/UnitPreferences.h>

namespace mg {
bool UnitPreferences::apply(const Selection& selected) noexcept {
    const auto types = UnitType::all();
    if (types.size() != selected.size()) return false;
    for (std::size_t i = 0; i < types.size(); ++i)
        if (!types[i]->unit(selected[i])) return false;
    units_ = selected;
    return true;
}

UnitIndex UnitPreferences::get(const UnitType* type) const noexcept {
    const auto types = UnitType::all();
    for (std::size_t i = 0; i < types.size() && i < units_.size(); ++i)
        if (types[i] == type) return units_[i];
    return BASE_UNIT;
}
}
