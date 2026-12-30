#include <doctest/doctest.h>

#include <multigauge/graphics/colors/ColorResolver.h>
#include <multigauge/graphics/colors/StaticColor.h>
#include <multigauge/graphics/colors/ValueColor.h>
#include <multigauge/json/Json.h>
#include <multigauge/properties/Codec.h>
#include <multigauge/value/ValueRegistry.h>

namespace {

using namespace mg::graphics;

class RecursiveColor final : public Color {
public:
    OwnedColor clone() const override { return std::make_unique<RecursiveColor>(); }

protected:
    rgba resolveUncached(const ColorResolver::Frame& frame) const noexcept override {
        return frame.resolve(*this);
    }
};

ColorResolver::Frame makeFrame(ColorFrame& frame, ColorResolver& resolver, UserPalette& palette, const mg::ValueRegistry& valueRegistry, const mg::UnitPreferences& unitPreferences) {
    frame.refresh(std::chrono::microseconds{}, palette, valueRegistry, unitPreferences);
    return resolver.beginFrame(frame);
}

} // namespace

TEST_CASE("RGBA hex strings own independent null-terminated text") {
    const rgba first(0x01, 0xAB, 0x0F, 0xFF);
    const rgba second(0xFF, 0x00, 0x10, 0x8E);
    const auto firstHex = first.toHex();
    const auto secondHex = second.toHex();
    CHECK(std::string_view(firstHex.data()) == "#01AB0FFF");
    CHECK(std::string_view(secondHex.data()) == "#FF00108E");
    CHECK(firstHex.back() == '\0');
    CHECK(secondHex.back() == '\0');
    rgba roundTrip;
    REQUIRE(rgba::fromString(firstHex.data(), roundTrip));
    CHECK(roundTrip.r == first.r);
    CHECK(roundTrip.g == first.g);
    CHECK(roundTrip.b == first.b);
    CHECK(roundTrip.a == first.a);
}

TEST_CASE("color resolver requires a live frame token") {
    StaticColor color(rgba{1, 2, 3, 4});
    ColorResolver resolver;
    const rgba fallback = ColorResolver::Frame{}.resolve(color);
    CHECK(fallback.r == 0);
    CHECK(fallback.g == 0);
    CHECK(fallback.b == 0);
    CHECK(fallback.a == 0);
}

TEST_CASE("color resolver detects recursive definitions deterministically") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    ColorFrame frame;
    ColorResolver resolver;
    UserPalette palette;
    const auto token = makeFrame(frame, resolver, palette, valueRegistry, unitPreferences);
    RecursiveColor color;
    const rgba resolved = token.resolve(color);
    CHECK(resolved.r == 0);
    CHECK(resolved.g == 0);
    CHECK(resolved.b == 0);
    CHECK(resolved.a == 0);
}

TEST_CASE("color resolver never allocates while resolving") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    ColorFrame frame;
    UserPalette palette;
    ColorResolver resolver(1);
    const auto token = makeFrame(frame, resolver, palette, valueRegistry, unitPreferences);
    StaticColor first(rgba{1, 2, 3, 255});
    StaticColor second(rgba{4, 5, 6, 255});

    CHECK(token.resolve(first).r == 1);
    const rgba exhausted = token.resolve(second);
    CHECK(exhausted.r == 0);
    CHECK(exhausted.a == 0);
}

TEST_CASE("value colors use an indexed frame snapshot and normalized ramps") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    const auto rpm = mg::ValueRegistry::handle(mg::BuiltInValue::engineRPM);

    ColorTimeline ramp;
    REQUIRE(ramp.addKeyframe(rgba{0, 0, 0, 255}, 0.0F));
    REQUIRE(ramp.addKeyframe(rgba{255, 0, 0, 255}, 1.0F));
    ValueColor color(mg::ValueRef(valueRegistry, rpm), std::move(ramp));

    REQUIRE(valueRegistry.set(rpm, valueRegistry.minimum(rpm)));
    ColorFrame frame;
    ColorResolver resolver;
    UserPalette palette;
    auto token = makeFrame(frame, resolver, palette, valueRegistry, unitPreferences);
    const rgba first = token.resolve(color);

    // Mutation after the snapshot cannot affect this frame.
    REQUIRE(valueRegistry.set(rpm, valueRegistry.maximum(rpm)));
    const rgba sameFrame = token.resolve(color);
    CHECK(sameFrame.r == first.r);

    token = makeFrame(frame, resolver, palette, valueRegistry, unitPreferences);
    const rgba nextFrame = token.resolve(color);
    CHECK(first.r == 0);
    CHECK(nextFrame.r == 255);
    REQUIRE(valueRegistry.invalidate(rpm));
}

TEST_CASE("color ramps serialize complete normalized nested definitions") {
    const mg::json::Document input = mg::json::parse(R"({"keyframes":[{"pos":0,"color":"#000000FF"},{"pos":1,"color":{"type":"user","slot":"secondary"}}]})");
    REQUIRE(input.valid());

    ColorTimeline ramp;
    REQUIRE(mg::Codec<ColorTimeline>::decode(input.root(), ramp));
    CHECK(ramp.size() == 2);
    CHECK(ramp.valid());

    mg::json::Document output = mg::json::object();
    auto writer = output.writer();
    REQUIRE(mg::Codec<ColorTimeline>::encode(writer, ramp));
    CHECK(output.root().member("keyframes").isArray());
    CHECK(output.root().member("keyframes").size() == 2);
}
