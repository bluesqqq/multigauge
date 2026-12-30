#include <doctest/doctest.h>

#include <array>
#include <ostream>
#include <multigauge/text/EmbeddedText.h>

TEST_CASE("EmbeddedText preserves source and renders into fixed storage") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    mg::text::EmbeddedText text("RPM: {engineRPM.0}");
    CHECK(text.hasEmbeds(valueRegistry));
    CHECK(text.sourceView() == "RPM: {engineRPM.0}");

    std::array<char, 64> storage{};
    mg::text::TextBuffer output(storage.data(), storage.size());
    REQUIRE(text.render(output, valueRegistry, unitPreferences));
    CHECK(output.view() == "RPM: 0rpm");
}

TEST_CASE("EmbeddedText leaves ordinary strings unchanged") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    mg::text::EmbeddedText text("static text");
    CHECK_FALSE(text.hasEmbeds(valueRegistry));

    std::array<char, 32> storage{};
    mg::text::TextBuffer output(storage.data(), storage.size());
    REQUIRE(text.render(output, valueRegistry, unitPreferences));
    CHECK(output.view() == "static text");
}

TEST_CASE("cached EmbeddedText refreshes removed and newly defined user bindings") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    valueRegistry.clearUsers();
    mg::text::EmbeddedText text("{cacheValue.0}");
    std::array<char, 64> storage{};
    mg::text::TextBuffer output(storage.data(), storage.size());
    REQUIRE(text.render(output, valueRegistry, unitPreferences));
    CHECK(output.view() == text.source());
    const auto first = valueRegistry.add("cacheValue", "Cache", mg::percentage, 0, 100);
    REQUIRE(first.valid());
    REQUIRE(valueRegistry.set(first, 25));
    REQUIRE(text.render(output, valueRegistry, unitPreferences));
    CHECK(output.view() == "25%");
    REQUIRE(valueRegistry.remove(first));
    REQUIRE(text.render(output, valueRegistry, unitPreferences));
    CHECK(output.view() == text.source());
    const auto second = valueRegistry.add("cacheValue", "Cache", mg::percentage, 0, 100);
    REQUIRE(second.valid());
    REQUIRE(valueRegistry.set(second, 42));
    REQUIRE(text.render(output, valueRegistry, unitPreferences));
    CHECK(output.view() == "42%");
    text.setSource("changed {cacheValue.0}");
    REQUIRE(text.render(output, valueRegistry, unitPreferences));
    CHECK(output.view() == "changed 42%");
    valueRegistry.clearUsers();
}

TEST_CASE("EmbeddedText codec remains a JSON string codec") {
    mg::ValueRegistry valueRegistry;
    mg::text::EmbeddedText text;
    mg::json::Document source = mg::json::parse("\"Value: {engineRPM}\"");
    REQUIRE(mg::decodeAny(source.root(), text, &valueRegistry));
    CHECK(text.source() == "Value: {engineRPM}");

    mg::json::Document encoded = mg::json::object(); auto writer = encoded.writer(); REQUIRE(mg::encodeAny(writer, text, &valueRegistry));
    std::string_view value; REQUIRE(encoded.root().read(value)); CHECK(value == "Value: {engineRPM}");
}

TEST_CASE("EmbeddedText reports fixed-buffer overflow without partial output") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    mg::text::EmbeddedText text("prefix {engineRPM} suffix");
    std::array<char, 8> storage{};
    mg::text::TextBuffer output(storage.data(), storage.size());

    CHECK_FALSE(text.render(output, valueRegistry, unitPreferences));
    CHECK_FALSE(output.ok());
}
