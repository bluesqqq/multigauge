#include <doctest/doctest.h>
#include <multigauge/gauge/elements/Graph.h>
#include <multigauge/graphics/Graphics.h>
#include <multigauge/value/ValueRegistry.h>
#include "TextGraphicsContext.h"
#include <multigauge/utils/Math.h>

TEST_CASE("Graph keeps time interpolation through growth, wrapping and window changes") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    const auto rpm = mg::ValueRegistry::handle(mg::BuiltInValue::engineRPM);
    mg::gauge::Graph graph;
    auto definition = mg::json::parse(R"({"seconds":2,"value":"engineRPM","graphColor":"#ffffff"})");
    REQUIRE(graph.loadProperties(definition.root(), &valueRegistry));
    TextGraphicsContext context;
    mg::graphics::Graphics graphics(context);
    mg::graphics::ColorFrame frame;
    mg::graphics::UserPalette palette;
    frame.refresh({}, palette, valueRegistry, unitPreferences);
    graphics.beginFrame(frame);
    REQUIRE(valueRegistry.set(rpm, 0));
    graph.update(std::chrono::milliseconds(0), valueRegistry);
    for (int index = 1; index <= 200; ++index) {
        REQUIRE(valueRegistry.set(rpm, float(index % 7) * 1000));
        graph.update(std::chrono::milliseconds(100), valueRegistry);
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
    REQUIRE(graph.loadProperties(shorter.root(), &valueRegistry));
    // Duplicate timestamps retain the newest value, and the expired boundary
    // sample still supports interpolation after pruning to the shorter window.
    graph.update(std::chrono::milliseconds(0), valueRegistry);
    context.rectangles.clear();
    graph.draw(graphics, {0,0,20,100});
    REQUIRE(context.rectangles.size() == 3);
    CHECK(context.rectangles[0].y == 25); // index 195: 6000 RPM
    CHECK(context.rectangles[1].y == 81); // halfway between indices 197 and 198
    CHECK(context.rectangles[2].y == 50); // index 200: 4000 RPM
}

TEST_CASE("Graph drawing matches independent newest-first interpolation with duplicate times") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    const auto rpm = mg::ValueRegistry::handle(mg::BuiltInValue::engineRPM);
    mg::gauge::Graph graph;
    auto definition = mg::json::parse(R"({"seconds":2,"value":"engineRPM","graphColor":"#ffffff"})");
    REQUIRE(graph.loadProperties(definition.root(), &valueRegistry));
    TextGraphicsContext context;
    mg::graphics::Graphics graphics(context);
    mg::graphics::ColorFrame frame;
    mg::graphics::UserPalette palette;
    frame.refresh({}, palette, valueRegistry, unitPreferences);
    graphics.beginFrame(frame);
    struct Sample { std::uint64_t time; float value; };
    std::vector<Sample> history;
    std::uint64_t now = 0;
    for (int i = 0; i < 1000; ++i) {
        const unsigned delta = i % 4 == 0 ? 0 : unsigned(i * 17 % 83);
        now += delta;
        const float value = float(i * 137 % 8000);
        REQUIRE(valueRegistry.set(rpm, value));
        graph.update(std::chrono::milliseconds(delta), valueRegistry);
        history.insert(history.begin(), {now, value});
        while (history.size() > 1 && now - history[history.size()-2].time > 2000) history.pop_back();
        context.rectangles.clear();
        graph.draw(graphics, {3,7,230,100});
        REQUIRE(context.rectangles.size() == 24);
        for (int column = 0; column < 24; ++column) {
            const auto offset = std::uint64_t(std::lround((1.0f - float(column*10)/230.0f)*2000.0f));
            const auto time = now > offset ? now - offset : 0;
            float expected = history.back().value;
            if (time >= history.front().time) expected = history.front().value;
            else if (time > history.back().time) {
                for (std::size_t index=0; index+1<history.size(); ++index) {
                    const auto& newer=history[index]; const auto& older=history[index+1];
                    if (newer.time >= time && time >= older.time) {
                        expected = newer.time == older.time ? newer.value : mg::utils::lerp(newer.value,older.value,
                            float(newer.time-time)/float(newer.time-older.time));
                        break;
                    }
                }
            }
            CHECK(context.rectangles[column].y == int(mg::utils::mapf(expected,0,8000,107,7)));
        }
    }
}

TEST_CASE("graph bounds zero-delta and dense long-window history") {
    mg::ValueRegistry valueRegistry;
    mg::gauge::Graph graph;
    auto definition = mg::json::parse(R"({"seconds":3600,"value":"engineRPM"})");
    REQUIRE(graph.loadProperties(definition.root(), &valueRegistry));
    mg::ResourcePolicy policy;
    policy.maxGraphSamples = 32;
    std::size_t work = 0;
    REQUIRE(graph.configureResources(policy, work, &valueRegistry));
    for (int i = 0; i < 100000; ++i) graph.update(std::chrono::microseconds{}, valueRegistry);
    CHECK(graph.sampleCount() <= 2);
    for (int i = 0; i < 10000; ++i) graph.update(std::chrono::milliseconds(1), valueRegistry);
    CHECK(graph.sampleCount() <= 32);
}
