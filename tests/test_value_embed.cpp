#include <doctest/doctest.h>

#include <array>
#include <ostream>
#include <multigauge/text/EmbeddedText.h>

TEST_CASE("EmbeddedText preserves source and renders into fixed storage") {
    mg::text::EmbeddedText text("RPM: {engineRPM.0}");
    CHECK(text.hasEmbeds());
    CHECK(text.sourceView() == "RPM: {engineRPM.0}");

    std::array<char, 64> storage{};
    mg::text::TextBuffer output(storage.data(), storage.size());
    REQUIRE(text.render(output));
    CHECK(output.view() == "RPM: 0rpm");
}

TEST_CASE("EmbeddedText leaves ordinary strings unchanged") {
    mg::text::EmbeddedText text("static text");
    CHECK_FALSE(text.hasEmbeds());

    std::array<char, 32> storage{};
    mg::text::TextBuffer output(storage.data(), storage.size());
    REQUIRE(text.render(output));
    CHECK(output.view() == "static text");
}

TEST_CASE("cached EmbeddedText refreshes removed and newly defined user bindings") {
    mg::ValueRegistry::clearUsers();
    mg::text::EmbeddedText text("{cacheValue.0}");
    std::array<char, 64> storage{};
    mg::text::TextBuffer output(storage.data(), storage.size());
    REQUIRE(text.render(output));
    CHECK(output.view() == text.source());
    const auto first = mg::ValueRegistry::add("cacheValue", "Cache", mg::percentage, 0, 100);
    REQUIRE(first.valid());
    REQUIRE(mg::ValueRegistry::set(first, 25));
    REQUIRE(text.render(output));
    CHECK(output.view() == "25%");
    REQUIRE(mg::ValueRegistry::remove(first));
    REQUIRE(text.render(output));
    CHECK(output.view() == text.source());
    const auto second = mg::ValueRegistry::add("cacheValue", "Cache", mg::percentage, 0, 100);
    REQUIRE(second.valid());
    REQUIRE(mg::ValueRegistry::set(second, 42));
    REQUIRE(text.render(output));
    CHECK(output.view() == "42%");
    text.setSource("changed {cacheValue.0}");
    REQUIRE(text.render(output));
    CHECK(output.view() == "changed 42%");
    mg::ValueRegistry::clearUsers();
}

TEST_CASE("EmbeddedText codec remains a JSON string codec") {
    mg::text::EmbeddedText text;
    mg::json::Document source = mg::json::parse("\"Value: {engineRPM}\"");
    REQUIRE(mg::decodeAny(source.root(), text));
    CHECK(text.source() == "Value: {engineRPM}");

    mg::json::Document encoded = mg::json::object(); auto writer = encoded.writer(); REQUIRE(mg::encodeAny(writer, text));
    std::string_view value; REQUIRE(encoded.root().read(value)); CHECK(value == "Value: {engineRPM}");
}

TEST_CASE("EmbeddedText reports fixed-buffer overflow without partial output") {
    mg::text::EmbeddedText text("prefix {engineRPM} suffix");
    std::array<char, 8> storage{};
    mg::text::TextBuffer output(storage.data(), storage.size());

    CHECK_FALSE(text.render(output));
    CHECK_FALSE(output.ok());
}
