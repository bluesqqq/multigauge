#pragma once

#include <multigauge/gauge/ticks/TickStyle.h>
#include <multigauge/properties/meta/Inspector.h>
#include <optional>
#include <vector>
#include <cstdint>

namespace mg::gauge {
using ::mg::graphics::PaintTimeline;

/// @brief Defines an inherited child tick style.
struct SubTick : public ::mg::PropertyObject {
    MG_EDITOR_NAME("Tick")
    int divisions = 1;
    std::optional<float> length;
    std::optional<float> thickness;
    std::optional<TickStyle> style;
    std::optional<PaintTimeline> paint;
    std::optional<TickValueStyle> valueStyle;
    /// @brief Returns the interval between child ticks.
    float getInterval(float lower, float upper) const { return (upper - lower) / static_cast<float>(std::int64_t(divisions) + 1); }

    /// Visits child positions in order without allocating storage.
    template <typename Visitor>
    void forEachPosition(float lower, float upper, Visitor&& visit) const {
        if (divisions <= 0) return;
        const float interval = getInterval(lower, upper);
        for (std::int64_t i = 0; i <= divisions; ++i)
            visit(lower + (i * interval));
    }

    /// @brief Returns child tick positions for an interval.
    std::vector<float> getPositions(float lower, float upper) const {
        std::vector<float> positions;
        forEachPosition(lower, upper, [&](float position) { positions.push_back(position); });
        return positions;
    }

    MG_PROPS_BEGIN()
    MG_PROP(divisions, "divisions")
    MG_PROP(length, "length")
    MG_PROP(thickness, "thickness")
    MG_PROP(paint, "paint")
    MG_PROPS_END()

#if MG_BUILD_EDITOR
    MG_INSPECTOR_BEGIN()
    MG_SECTION("Subticks", {
        MG_PROPERTY("divisions", "Divisions", widget::number);
        MG_PROPERTY("length", "Length", widget::number);
        MG_PROPERTY("thickness", "Thickness", widget::number);
    });
    MG_INSPECTOR_END()
#endif

public:
};
} // namespace mg::gauge
