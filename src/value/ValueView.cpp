#include <multigauge/value/ValueView.h>
#include <multigauge/value/UnitPreferences.h>

#include <algorithm>

namespace mg {

UnitIndex ValueView::getUnitIndex(const ValueRegistry& values, const UnitPreferences& preferences) const noexcept { return unitIndex_.has_value() ? unitIndex_.value() : preferences.get(value_.unit(values)); }

ValueView::ValueView() noexcept {}

ValueView::ValueView(const ValueRegistry& values, std::string_view id) : value_(values, id) {}

Measurement ValueView::valueBase(const ValueRegistry& values) const noexcept {
    if (!value_.exists(values)) return 0.0f;
    Measurement result = value_.value(values);
    if (minimumBase_.has_value()) result = std::max(minimumBase_.value(), result);
    if (maximumBase_.has_value()) result = std::min(maximumBase_.value(), result);
    return result;
}

Measurement ValueView::value(const ValueRegistry& values, const UnitPreferences& preferences) const noexcept {
    if (!value_.exists(values)) return 0.0f;
    const UnitType* unitType = value_.unit(values);
    return unitType ? unitType->convertFromBase(valueBase(values), getUnitIndex(values, preferences)) : 0.0F;
}

Measurement ValueView::interpolationValue(const ValueRegistry& values) const noexcept {
    if (!value_.exists(values)) return 0.5f;
    Measurement minimum = minimumBase(values);
    Measurement maximum = maximumBase(values);

    if (minimum == maximum) return 0.5f;

    return (valueBase(values) - minimum) / (maximum - minimum);
}

Measurement ValueView::minimumBase(const ValueRegistry& values) const noexcept {
    if (!value_.exists(values)) return 0.0f;
    return minimumBase_.has_value() ? minimumBase_.value() : value_.minimum(values);
}

Measurement ValueView::maximumBase(const ValueRegistry& values) const noexcept {
    if (!value_.exists(values)) return 1.0f;
    return maximumBase_.has_value() ? maximumBase_.value() : value_.maximum(values);
}

Measurement ValueView::minimum(const ValueRegistry& values, const UnitPreferences& preferences) const noexcept {
    if (!value_.exists(values)) return 0.0f;
    const UnitType* unitType = value_.unit(values);
    return unitType ? unitType->convertFromBase(minimumBase(values), getUnitIndex(values, preferences)) : 0.0F;
}

Measurement ValueView::maximum(const ValueRegistry& values, const UnitPreferences& preferences) const noexcept {
    if (!value_.exists(values)) return 1.0f;
    const UnitType* unitType = value_.unit(values);
    return unitType ? unitType->convertFromBase(maximumBase(values), getUnitIndex(values, preferences)) : 1.0F;
}

const Unit* ValueView::unit(const ValueRegistry& values, const UnitPreferences& preferences) const noexcept {
    if (!value_.exists(values)) return nullptr;

    const UnitType* unitType = value_.unit(values);
    if (!unitType) return nullptr;

    if (const Unit* selectedUnit = unitType->unit(getUnitIndex(values, preferences))) {
        return selectedUnit;
    }

    return &unitType->baseUnit();
}

std::string ValueView::valueString(const ValueRegistry& values, const UnitPreferences& preferences, bool includeAbbreviation) const {
    const UnitType* unitType = value_.unit(values);
    return unitType ? unitType->formatValue(value(values, preferences), getUnitIndex(values, preferences), includeAbbreviation) : "n/a";
}

std::string_view ValueView::name(const ValueRegistry& values) const noexcept {
    return value_.exists(values) ? value_.name(values) : "n/a";
}

} // namespace mg
