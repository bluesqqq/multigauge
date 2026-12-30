#pragma once

#include <memory>
#include <vector>

#include <multigauge/gauge/Element.h>
#include <multigauge/gauge/ticks/TickList.h>
#include <multigauge/graphics/colors/Color.h>
#include <multigauge/value/ValueView.h>

namespace mg {

namespace gauge {

/// @brief A drawable component owned by a Radial element.
class RadialPart : public ::mg::PropertyObject {
public:
    using OwnedPart = std::unique_ptr<RadialPart>;
    MG_POLYMORPHIC_REGISTRY(OwnedPart)
    virtual ~RadialPart() = default;
    virtual bool resourceWork(float, float, std::size_t, std::size_t&) const { return true; }

    /// @brief Draws this part with the radial's shared value and geometry.
    virtual void draw(::mg::graphics::Graphics&, ::mg::Point<float>, float,const ::mg::ValueView&, const ValueRegistry&, float, float) const = 0;
    /// @brief Updates transient state from the radial's shared value.
    virtual void update(const ::mg::ValueView&, const ValueRegistry&) {}
};

/// @brief Draws a value-driven radial needle.
class NeedlePart final : public RadialPart {
    MG_EDITOR_NAME("Needle")
    MG_TYPE_ID("needle")

public:
    void draw(::mg::graphics::Graphics&, ::mg::Point<float>, float, const ::mg::ValueView&, const ValueRegistry&, float, float) const override;

private:
    ::mg::graphics::Paint paint_;
    float radius_ = 1.0F;

    MG_PROPS_BEGIN()
        MG_PROP(paint_, "paint")
        MG_PROP(radius_, "radius")
    MG_PROPS_END()

#if MG_BUILD_EDITOR
    MG_INSPECTOR_BEGIN()
        MG_SECTION("Needle", {
            MG_PROPERTY("paint.fill", "Fill", widget::color);
            MG_PROPERTY("paint.stroke", "Stroke", widget::color);
            MG_PROPERTY("paint.thickness", "Stroke Width", widget::number);
            MG_PROPERTY("radius", "Radius", widget::number);
        });
    MG_INSPECTOR_END()
#endif
};

/// @brief Draws a circular tick scale.
class ScalePart final : public RadialPart {
    MG_EDITOR_NAME("Scale")
    MG_TYPE_ID("scale")

public:
    void draw(::mg::graphics::Graphics&, ::mg::Point<float>, float, const ::mg::ValueView&, const ValueRegistry&, float, float) const override;
    void update(const ::mg::ValueView&, const ValueRegistry&) override;
    bool resourceWork(float lower, float upper, std::size_t limit, std::size_t& work) const override {
        return ticks_.resourceWork(lower, upper, limit, work);
    }

private:
    ::mg::gauge::TickList ticks_;
    float radius_ = 1.0F;

    MG_PROPS_BEGIN()
        MG_PROP(ticks_, "ticks")
        MG_PROP(radius_, "radius")
    MG_PROPS_END()

#if MG_BUILD_EDITOR
    MG_INSPECTOR_BEGIN()
        MG_SECTION("Scale", { MG_PROPERTY("radius", "Radius", widget::number); });
        MG_INCLUDE("ticks");
    MG_INSPECTOR_END()
#endif
};

/// @brief Draws a value-driven circular gauge and its embedded visual parts.
class Radial final : public Element {
    MG_EDITOR_NAME("Radial")
    MG_TYPE_ID("radial")

public:
    Radial() : Element(staticTypeId()) {}
    bool configureResources(const ResourcePolicy& policy, std::size_t& work, const ValueRegistry* values) override {
        for (const auto& part : parts_) if (part && !part->resourceWork(values ? value_.minimumBase(*values) : 0.0F, values ? value_.maximumBase(*values) : 1.0F, policy.maxTickWork, work)) return false;
        return true;
    }
    void draw(::mg::graphics::Graphics&, const ::mg::Rect<float>&) const override;
    void update(std::chrono::microseconds, const ValueRegistry& values) override;

private:
    ::mg::ValueView value_;
    float startAngle_ = 0.0F;
    float endAngle_ = 360.0F;
    std::vector<RadialPart::OwnedPart> parts_;

    MG_PROPS_PARENT(Element)
    MG_PROPS_BEGIN()
        MG_PROP(value_, "value")
        MG_PROP(startAngle_, "startAngle")
        MG_PROP(endAngle_, "endAngle")
        MG_PROP(parts_, "parts")
    MG_PROPS_END()

#if MG_BUILD_EDITOR
    MG_INSPECTOR_BEGIN()
        MG_SECTION("Radial", {
            MG_INCLUDE("value");
            MG_ROW({ MG_PROPERTY("startAngle", "Start Angle", widget::number); MG_PROPERTY("endAngle", "End Angle", widget::number); });
        });
        MG_SECTION("Parts", { MG_PROPERTY("parts", "Parts", widget::collection); });
        MG_INCLUDE("layout");
    MG_INSPECTOR_END()
#endif
};

} // namespace gauge

template <> struct MgPolymorphicRegistryTraits<gauge::RadialPart::OwnedPart> {
    static constexpr bool supported = true;
    static bool getTypesMeta(json::Writer& writer) { return gauge::RadialPart::registry().writeTypesMeta(writer); }
};

CODEC_BEGIN(gauge::RadialPart::OwnedPart)
    DECODE();
    ENCODE();
CODEC_END()

} // namespace mg
