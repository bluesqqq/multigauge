#include <doctest/doctest.h>

#include <ostream>

#include <multigauge/value/ValueView.h>

namespace {
mg::json::Document viewDocument(const char* id, float minimum, float maximum, int unitIndex) {
    mg::json::Document document = mg::json::object();
    auto writer = document.writer();
    writer.writeObject([&](mg::json::ObjectWriter& object) { return object.write("id", id) && object.write("min", minimum) && object.write("max", maximum) && object.write("unitIndex", unitIndex); });
    return document;
}
}

TEST_CASE("ValueView applies serialized limits") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    const auto temperature = mg::ValueRegistry::handle(mg::BuiltInValue::engineCoolantTemp);
    REQUIRE(valueRegistry.set(temperature, 110.0f));
    auto document = viewDocument("engineCoolantTemp", 20.0f, 80.0f, 1);
    mg::ValueView view;
    REQUIRE(mg::decodeAny(document.root(), view, &valueRegistry));
    CHECK(view.minimumBase(valueRegistry) == doctest::Approx(20.0f));
    CHECK(view.maximumBase(valueRegistry) == doctest::Approx(80.0f));
    CHECK(view.unit(valueRegistry, unitPreferences)->abbreviation == "F");
    REQUIRE(valueRegistry.invalidate(temperature));
}

TEST_CASE("ValueView restores optional defaults and rejects unsupported values") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    const auto temperature = mg::ValueRegistry::handle(mg::BuiltInValue::engineCoolantTemp);
    REQUIRE(valueRegistry.exists(temperature));
    auto document = viewDocument("engineCoolantTemp", 20.0f, 80.0f, 127);
    mg::ValueView view;
    REQUIRE(mg::decodeAny(document.root(), view, &valueRegistry));
    REQUIRE(view.unit(valueRegistry, unitPreferences) != nullptr);
    CHECK(view.unit(valueRegistry, unitPreferences)->abbreviation == "C");

    const auto nullValue = mg::json::parse("null");
    CHECK(view.setProperty("min", nullValue.root(), &valueRegistry));
    CHECK(view.setProperty("max", nullValue.root(), &valueRegistry));
    CHECK(view.setProperty("unitIndex", nullValue.root(), &valueRegistry));
    CHECK(view.minimumBase(valueRegistry) == doctest::Approx(-40.0f));
    CHECK(view.maximumBase(valueRegistry) == doctest::Approx(120.0f));

    const auto number = mg::json::parse("1");
    CHECK_FALSE(mg::decodeAny(number.root(), view, &valueRegistry));
}

TEST_CASE("ValueView supports shorthand and serialization") {
    mg::ValueRegistry valueRegistry;
    auto shorthand = mg::json::parse("\"engineRPM\"");
    mg::ValueView view;
    REQUIRE(mg::decodeAny(shorthand.root(), view, &valueRegistry));
    auto encoded = mg::json::object();
    auto writer = encoded.writer();
    REQUIRE(mg::encodeAny(writer, view, &valueRegistry));
    std::string_view id;
    REQUIRE(encoded.root().read(id));
    CHECK(id == "engineRPM");
}
