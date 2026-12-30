#include <ostream>

#include <doctest/doctest.h>

#include <multigauge/value/ValueRegistry.h>

TEST_CASE("ValueRegistry exposes stable built-ins and clamps measurements") {
    mg::ValueRegistry valueRegistry;
    const auto rpm = mg::ValueRegistry::handle(mg::BuiltInValue::engineRPM);
    CHECK(valueRegistry.id(rpm) == "engineRPM");
    CHECK(valueRegistry.name(rpm) == "RPM");
    REQUIRE(valueRegistry.set(rpm, 9000.0F));
    CHECK(valueRegistry.value(rpm) == doctest::Approx(8000.0F));
    REQUIRE(valueRegistry.set(rpm, -1.0F));
    CHECK(valueRegistry.value(rpm) == doctest::Approx(0.0F));
    CHECK(valueRegistry.available(rpm));
    REQUIRE(valueRegistry.invalidate(rpm));
    CHECK_FALSE(valueRegistry.available(rpm));
    REQUIRE(valueRegistry.set(rpm, valueRegistry.minimum(rpm)));
}

TEST_CASE("ValueRegistry keeps bounded user definitions and invalidates stale handles") {
    mg::ValueRegistry valueRegistry;
    valueRegistry.clearUsers();
    const auto handle = valueRegistry.add("customRPM", "Custom RPM", mg::revolutions, 10.0F, 90.0F);
    REQUIRE(handle.valid());
    CHECK(handle.isUser());
    CHECK(valueRegistry.resolve("customRPM") == handle);
    REQUIRE(valueRegistry.set(handle, 100.0F));
    CHECK(valueRegistry.value(handle) == doctest::Approx(90.0F));
    REQUIRE(valueRegistry.remove(handle));
    CHECK_FALSE(valueRegistry.exists(handle));
    const auto replacement = valueRegistry.add("customRPM", "Custom RPM", mg::revolutions, 0.0F, 100.0F);
    REQUIRE(replacement.valid());
    CHECK(replacement != handle);
    valueRegistry.clearUsers();
}
