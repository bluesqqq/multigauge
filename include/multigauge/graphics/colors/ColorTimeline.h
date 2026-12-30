#pragma once

#include <cstddef>
#include <algorithm>
#include <cmath>
#include <vector>

#include <multigauge/graphics/colors/Color.h>

namespace mg::graphics {

struct ColorKeyframe : public ::mg::PropertyObject {
    MG_EDITOR_NAME("Gradient Stop")

    float position = 0.0F; // normalized [0, 1]
    OwnedColor color;

    MG_PROPS_BEGIN()
    MG_PROP(position, "pos")
    MG_PROP(color, "color")
    MG_PROPS_END()

#if MG_BUILD_EDITOR
    MG_INSPECTOR_BEGIN()
    MG_SECTION("Gradient Stop", {
        MG_CONTROL(widget::colorKeyframe, {
            MG_BIND("position", "pos"),
            MG_BIND("color", "color"),
        });
    });
    MG_INSPECTOR_END()
#endif

public:
    ColorKeyframe() = default;
    ColorKeyframe(OwnedColor color, float position);
    ColorKeyframe(const ColorKeyframe& other);
    ColorKeyframe& operator=(const ColorKeyframe& other);
    ColorKeyframe(ColorKeyframe&&) noexcept = default;
    ColorKeyframe& operator=(ColorKeyframe&&) noexcept = default;
};

} // namespace mg::graphics

namespace mg::props::detail {

template <>
struct InspectorCollectionTraits<std::vector<::mg::graphics::ColorKeyframe>> {
    static constexpr bool supported = true;

    static bool normalize(std::vector<::mg::graphics::ColorKeyframe>& keyframes) {
        std::sort(keyframes.begin(), keyframes.end(), [](const auto& left, const auto& right) {
            return left.position < right.position;
        });
        float previous = -1.0F;
        for (const auto& keyframe : keyframes) {
            if (!keyframe.color || !std::isfinite(keyframe.position) ||
                keyframe.position < 0.0F || keyframe.position > 1.0F ||
                keyframe.position <= previous) return false;
            previous = keyframe.position;
        }
        return true;
    }

    static bool writeDefault(const std::vector<::mg::graphics::ColorKeyframe>& keyframes,
                             json::Writer& writer, const ValueRegistry* values) {
        float previous = 0.0F;
        float widestLeft = 0.0F;
        float widestRight = 1.0F;
        float widest = -1.0F;
        const ::mg::graphics::OwnedColor* color = nullptr;
        for (const auto& keyframe : keyframes) {
            if (keyframe.position - previous > widest) {
                widestLeft = previous;
                widestRight = keyframe.position;
                widest = widestRight - widestLeft;
                color = keyframe.color ? &keyframe.color : nullptr;
            }
            previous = keyframe.position;
        }
        if (1.0F - previous > widest) {
            widestLeft = previous;
            widestRight = 1.0F;
            widest = widestRight - widestLeft;
            color = keyframes.empty() || !keyframes.back().color ? nullptr : &keyframes.back().color;
        }
        return writer.writeObject([&](json::ObjectWriter& object) {
            if (!object.write("pos", (widestLeft + widestRight) * 0.5F)) return false;
            return object.writeValue("color", [&](json::Writer& value) {
                return color && *color ? encodeAny(value, (*color)->clone(), values) : value.write("#000000FF");
            });
        });
    }
};

} // namespace mg::props::detail

namespace mg::graphics {

/// A normalized color ramp. Position mapping belongs to ValueColor/TimeColor;
/// interpolation always happens in this fixed [0, 1] domain.
class ColorTimeline : public ::mg::PropertyObject {
    MG_EDITOR_NAME("Gradient")
    CODEC_FRIEND(ColorTimeline)

    std::vector<ColorKeyframe> keyframes;
    MG_PROPS_BEGIN()
    MG_PROP(keyframes, "keyframes")
    MG_PROPS_END()

#if MG_BUILD_EDITOR
    MG_INSPECTOR_BEGIN()
    MG_SECTION("Gradient", {
        MG_CONTROL(widget::gradient, {
            MG_BIND("keyframes", "keyframes"),
        });
    });
    MG_INSPECTOR_END()
#endif

public:
    ColorTimeline() = default;
    explicit ColorTimeline(rgba color);
    explicit ColorTimeline(OwnedColor color);
    ColorTimeline(const ColorTimeline& other);
    ColorTimeline& operator=(const ColorTimeline& other);
    ColorTimeline(ColorTimeline&&) noexcept = default;
    ColorTimeline& operator=(ColorTimeline&&) noexcept = default;

    void clear();
    bool addKeyframe(rgba color, float position);
    bool addKeyframe(OwnedColor color, float position);
    bool addKeyframe(ColorKeyframe keyframe);

    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] bool empty() const noexcept;
    [[nodiscard]] bool valid() const noexcept;
    [[nodiscard]] rgba sample(float normalizedPosition, const ColorResolver::Frame& frame) const noexcept;

private:
    [[nodiscard]] std::size_t indexAt(float normalizedPosition) const noexcept;
};

using ColorRamp = ColorTimeline;

struct ResolvedPaint {
    bool fillEnabled = false;
    rgba fill{};
    bool strokeEnabled = false;
    rgba stroke{};
    float thickness = 1.0F;
};

struct PaintTimeline : public ::mg::PropertyObject {
    ColorTimeline fill;
    ColorTimeline stroke;
    float thickness = 1.0F;

    MG_PROPS_BEGIN()
    MG_PROP(fill, "fill")
    MG_PROP(stroke, "stroke")
    MG_PROP(thickness, "thickness")
    MG_PROPS_END()

#if MG_BUILD_EDITOR
    MG_INSPECTOR_BEGIN()
    MG_SECTION("Paint", {
        MG_PROPERTY("fill", "Fill Gradient", widget::gradient);
        MG_PROPERTY("stroke", "Stroke Gradient", widget::gradient);
        MG_PROPERTY("thickness", "Stroke Width", widget::number);
    });
    MG_INSPECTOR_END()
#endif

public:
    PaintTimeline() = default;
    PaintTimeline(ColorTimeline fill, ColorTimeline stroke, float thickness);
    [[nodiscard]] ResolvedPaint sample(float normalizedPosition, const ColorResolver::Frame& frame) const noexcept;
};

} // namespace mg::graphics

namespace mg {

CODEC_BEGIN(graphics::ColorTimeline)
    DECODE() {
        if (!v.isObject() || v.member(TYPE_KEY).valid()) {
            graphics::OwnedColor legacy;
            if (decodeAny(v, legacy, values)) {
                out = graphics::ColorTimeline(std::move(legacy));
                return true;
            }
        }

        std::vector<graphics::ColorKeyframe> stops;
        if (!v.isObject() || !decodeAny(v.member("keyframes"), stops, values)) return false;
        graphics::ColorTimeline decoded;
        for (auto& stop : stops) {
            if (!decoded.addKeyframe(std::move(stop))) return false;
        }
        out = std::move(decoded);
        return true;
    }

    ENCODE() {
        return out.writeObject([&](json::ObjectWriter& object) {
            return object.writeValue("keyframes", [&](json::Writer& writer) { return encodeAny(writer, v.keyframes, values); });
        });
    }
CODEC_END()

} // namespace mg
