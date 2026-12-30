#include <ostream>

#include <doctest/doctest.h>

#include <multigauge/value/ValueRef.h>

TEST_CASE("ValueRef is a compact registry handle") {
    mg::ValueRegistry valueRegistry;
    static_assert(sizeof(mg::ValueRef) == sizeof(mg::ValueHandle));

    const mg::ValueRef rpm(mg::BuiltInValue::engineRPM);
    REQUIRE(rpm.exists(valueRegistry));
    CHECK(rpm.id(valueRegistry) == "engineRPM");
    CHECK(rpm.name(valueRegistry) == "RPM");

    mg::ValueRef missing(valueRegistry, "future.value");
    CHECK_FALSE(missing.exists(valueRegistry));
    CHECK(missing.id(valueRegistry).empty());
}

TEST_CASE("ValueRef codec requires a registered value") {
    mg::ValueRegistry valueRegistry;
    mg::ValueRef decoded;
    const auto known = mg::json::parse("\"engineRPM\"");
    REQUIRE(mg::decodeAny(known.root(), decoded, &valueRegistry));
    CHECK(decoded.exists(valueRegistry));

    const auto unknown = mg::json::parse("\"future.value\"");
    CHECK_FALSE(mg::decodeAny(unknown.root(), decoded, &valueRegistry));
    CHECK_FALSE(decoded.exists(valueRegistry));
}
