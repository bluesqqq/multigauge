#include <doctest/doctest.h>
#include <multigauge/gauge/elements/Graph.h>
#include <multigauge/graphics/Graphics.h>
#include <multigauge/value/ValueRegistry.h>
#include "TextGraphicsContext.h"

TEST_CASE("Graph keeps time interpolation through growth, wrapping and window changes") {
    const auto rpm = mg::ValueRegistry::handle(mg::BuiltInValue::engineRPM);
    const float previous = mg::ValueRegistry::value(rpm);
    const bool available = mg::ValueRegistry::available(rpm);
    struct Restore {
        mg::ValueHandle handle; float value; bool available;
        ~Restore() { (void)mg::ValueRegistry::set(handle, value); if (!available) (void)mg::ValueRegistry::invalidate(handle); }
    } restore{rpm, previous, available};
    mg::gauge::Graph graph;
    auto definition = mg::json::parse(R"({"seconds":2,"value":"engineRPM","graphColor":"#ffffff"})");
    REQUIRE(graph.loadProperties(definition.root()));
    TextGraphicsContext context;
    mg::graphics::Graphics graphics(context);
    REQUIRE(mg::ValueRegistry::set(rpm, 0));
    graph.update(std::chrono::milliseconds(0));
    for (int index = 1; index <= 200; ++index) {
        REQUIRE(mg::ValueRegistry::set(rpm, float(index % 7) * 1000));
        graph.update(std::chrono::milliseconds(100));
        if (index < 20) continue;
        context.rectangles.clear();
        graph.draw(graphics, {0,0,20,100});
        REQUIRE(context.rectangles.size() == 3);
        for (int column = 0; column < 3; ++column) {
            const auto& bar = context.rectangles[column];
            CHECK(bar.x == column * 10);
            CHECK(bar.y == int(100.0f - float((index - 20 + column * 10) % 7) * 12.5f));
            CHECK(bar.height == 100 - bar.y);
        }
    }
    auto shorter = mg::json::parse(R"({"seconds":0.5})");
    REQUIRE(graph.loadProperties(shorter.root()));
    // Duplicate timestamps retain the newest value, and the expired boundary
    // sample still supports interpolation after pruning to the shorter window.
    graph.update(std::chrono::milliseconds(0));
    context.rectangles.clear();
    graph.draw(graphics, {0,0,20,100});
    REQUIRE(context.rectangles.size() == 3);
    CHECK(context.rectangles[0].y == 25); // index 195: 6000 RPM
    CHECK(context.rectangles[1].y == 81); // halfway between indices 197 and 198
    CHECK(context.rectangles[2].y == 50); // index 200: 4000 RPM
}
