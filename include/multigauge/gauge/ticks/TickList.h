#pragma once

#include <algorithm>
#include <limits>
#include <multigauge/ResourcePolicy.h>
#include <cmath>
#include <cstdint>
#include <multigauge/constants.h>
#include <multigauge/gauge/ticks/RootTick.h>
#include <multigauge/gauge/ticks/SubTick.h>
#include <multigauge/graphics/Graphics.h>
#include <multigauge/utils/Math.h>
#include <optional>
#include <utility>
#include <vector>

namespace mg::gauge {
using ::mg::Line;
using ::mg::Point;
using ::mg::graphics::Graphics;
using ::mg::graphics::PaintTimeline;
using ::mg::graphics::ResolvedPaint;
using ::mg::utils::inRange;
using ::mg::utils::lerp;

/// @brief Stores and renders a hierarchical list of gauge ticks.
class TickList : public ::mg::PropertyObject {
    MG_EDITOR_NAME("Tick List")
    RootTick root;
    std::vector<SubTick> subs;
    LengthAlignment align = LengthAlignment::OUTER;
    float offset = 0;
    float displayValue = 0;
    mutable float checkedLower_ = std::numeric_limits<float>::quiet_NaN();
    mutable float checkedUpper_ = std::numeric_limits<float>::quiet_NaN();
    mutable std::size_t workLimit_ = ResourcePolicy{}.maxTickWork;
    float lengthFactor = 2;
    float thicknessFactor = 0;
    float textSizeFactor = 1;
    float leftHighlightBase = 0;
    float leftHighlightFactor = 1;
    float leftHighlightDistance = 1000;
    float rightHighlightBase = 0;
    float rightHighlightFactor = 1;
    float rightHighlightDistance = 1000;
    float getLength(uint8_t index) const;
    float getThickness(uint8_t index) const;
    const TickStyle& getStyle(uint8_t index) const;
    const PaintTimeline& getColor(uint8_t index) const;
    const std::optional<TickValueStyle>& getValueStyle(uint8_t index) const;

    void drawLineTick(
        Graphics& g,
        Line<float> line,
        float thickness,
        const ResolvedPaint& paint
    ) const {
        g.setPaint(paint);
        g.drawLine(line.toInt(), thickness);
    }

    void drawCircleTick(Graphics&, Line<float>, float, const ResolvedPaint&) const {}

    void drawTriangleTick(Graphics&, Line<float>, float, const ResolvedPaint&) const {}

    void drawCircularTick(Graphics&, uint8_t, Point<float>, float, float, float, float) const;

    float getHighlightFactor(float value) const {
        const float delta = value - displayValue;
        if (delta < 0)
            return leftHighlightDistance <= 0 || delta <= -leftHighlightDistance
                       ? leftHighlightBase
                       : lerp(leftHighlightBase,
                              leftHighlightFactor,
                              1.f -
                                  std::min(1.f,
                                           static_cast<float>(abs(delta)) / leftHighlightDistance));
        if (delta > 0)
            return rightHighlightDistance <= 0 || delta >= rightHighlightDistance
                       ? rightHighlightBase
                       : lerp(rightHighlightBase,
                              rightHighlightFactor,
                              1.f - std::min(1.f,
                                             static_cast<float>(abs(delta)) /
                                                 rightHighlightDistance));
        return std::max(leftHighlightFactor, rightHighlightFactor);
    }


public:
    /// Conservative checked cost, including repeated traversal for each level.
    bool resourceWork(float lower, float upper, std::size_t limit, std::size_t& work) const {
        if (!std::isfinite(lower) || !std::isfinite(upper) || !(upper > lower) || subs.size() > 32) return false;
        double roots = 0;
        if (root.useDivisions) {
            if (root.divisions <= 0) return false;
            roots = double(root.divisions) + 1;
        } else {
            if (!std::isfinite(root.interval) || !(root.interval > 0)) return false;
            roots = std::ceil((double(upper) - lower) / root.interval) + 3;
        }
        if (!std::isfinite(roots) || roots > double(limit)) return false;
        std::size_t visits = static_cast<std::size_t>(roots);
        if (visits > limit - std::min(limit, work)) return false;
        work += visits;
        std::size_t pathCost = visits;
        for (const auto& sub : subs) {
            if (sub.divisions < 0) return false;
            const auto factor = sub.divisions == 0 ? std::size_t{0} : std::size_t(sub.divisions) + 1;
            if (factor && visits > limit / factor) return false;
            visits *= factor;
            if (visits > limit - pathCost) return false;
            pathCost += visits;
            if (pathCost > limit - work) return false;
            work += pathCost;
        }
        checkedLower_ = lower;
        checkedUpper_ = upper;
        workLimit_ = limit;
        return true;
    }

    /// @brief Draws ticks around a circular value range.
    void drawCircular(
        Graphics& graphics,
        Point<float> center,
        float radius,
        float startAngle,
        float endAngle,
        float startValue,
        float endValue
    ) const {
        if (startValue != checkedLower_ || endValue != checkedUpper_) {
            std::size_t work = 0;
            if (!resourceWork(startValue, endValue, workLimit_, work)) return;
        }
        const float start = startAngle * (PI / 180.f), end = endAngle * (PI / 180.f);
        const auto drawPosition = [&](std::size_t level, float position) {
            if (!inRange(position, 0.f, 1.f)) return;
            drawCircularTick(graphics, static_cast<uint8_t>(level), center, radius,
                             position, lerp(start, end, position),
                             lerp(startValue, endValue, position));
        };
        const auto visitLevel = [&](auto&& self, float lower, float upper,
                                    std::size_t index, std::size_t target) -> void {
            if (index >= subs.size()) return;
            const auto& tick = subs[index];
            const float interval = tick.getInterval(lower, upper);
            tick.forEachPosition(lower, upper, [&](float position) {
                if (index + 1 == target) drawPosition(target, position);
                else self(self, position, position + interval, index + 1, target);
            });
        };
        // Preserve the original deepest-level-first order. Visiting one level
        // at a time trades a little repeated arithmetic for no position buffers.
        const float interval = root.getInterval(startValue, endValue);
        for (std::size_t level = subs.size() + 1; level-- > 0;) {
            root.forEachPosition(startValue, endValue, offset, [&](float position) {
                if (level == 0) drawPosition(0, position);
                else visitLevel(visitLevel, position, position + interval, 0, level);
            });
        }
    }

    /// @brief Updates the value used for tick highlighting.
    void setValueView(float value) { displayValue = value; }

    MG_PROPS_BEGIN()
        MG_PROP(root, "root")
        MG_PROP(subs, "subs")
    MG_PROP(offset, "offset")
    MG_PROPS_END()

#if MG_BUILD_EDITOR
    MG_INSPECTOR_BEGIN()
    MG_INCLUDE("root");
    MG_SECTION("Subticks", {
        MG_PROPERTY("subs", "Levels", widget::tickLevels);
        MG_PROPERTY("offset", "Offset", widget::number);
    });
    MG_INSPECTOR_END()
#endif

public:
};
} // namespace mg::gauge
