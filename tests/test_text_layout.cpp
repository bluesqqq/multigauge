#include <doctest/doctest.h>
#include <multigauge/graphics/Graphics.h>
#include "TextGraphicsContext.h"
#include <multigauge/gauge/ticks/TickList.h>

TEST_CASE("text area reuse preserves wrapping alignment and shorter subsequent draws") {
    TextGraphicsContext context;
    mg::graphics::Graphics graphics(context);
    graphics.setTextPaint(mg::graphics::rgba{255,255,255}, "sans", mg::graphics::FontWeight::Normal, mg::graphics::FontSlant::Normal, 10);
    graphics.drawTextArea("alpha beta gamma", 10, 20, 100, 30, mg::Anchor::Center);
    REQUIRE(context.draws.size() == 2);
    CHECK(context.draws[0].text == "alpha beta");
    CHECK(context.draws[0].x == 10);
    CHECK(context.draws[0].y == 25);
    CHECK(context.draws[1].text == "gamma");
    CHECK(context.draws[1].x == 35);
    CHECK(context.draws[1].y == 35);
    context.draws.clear();
    graphics.drawTextArea("x", 0, 0, 100, 10, mg::Anchor::TopLeft);
    REQUIRE(context.draws.size() == 1);
    CHECK(context.draws[0].text == "x");
}

TEST_CASE("text area reuse preserves ellipses hyphens and explicit blank lines") {
    TextGraphicsContext context;
    mg::graphics::Graphics graphics(context);
    graphics.setTextPaint(mg::graphics::rgba{255,255,255}, "sans", mg::graphics::FontWeight::Normal, mg::graphics::FontSlant::Normal, 10);
    graphics.drawTextArea("alpha beta gamma delta", 0, 0, 100, 10, mg::Anchor::TopLeft, true, false);
    REQUIRE(context.draws.size() == 1);
    CHECK(context.draws[0].text == "alpha b...");
    context.draws.clear();
    graphics.drawTextArea("abcdefghijk", 0, 0, 60, 20, mg::Anchor::TopLeft, false, true);
    REQUIRE(context.draws.size() == 2);
    CHECK(context.draws[0].text == "abcde-");
    CHECK(context.draws[1].text == "fghijk");
    context.draws.clear();
    graphics.drawTextArea("\nalpha\n\nbeta", 0, 0, 100, 40, mg::Anchor::TopLeft);
    REQUIRE(context.draws.size() == 2);
    CHECK(context.draws[0].y == 10);
    CHECK(context.draws[1].y == 30);
}

TEST_CASE("radial traversal preserves deepest first order and observes changed offsets") {
    TextGraphicsContext context;
    mg::graphics::Graphics graphics(context);
    mg::gauge::TickList ticks;
    const auto source = mg::json::parse(R"({"root":{"divisions":2,"length":10,"thickness":1,"paint":{"fill":"#ffffff"}},"subs":[{"divisions":1,"length":5,"thickness":2}]})");
    REQUIRE(ticks.loadProperties(source.root()));
    ticks.drawCircular(graphics, {100,100}, 50, 0, 360, 0, 1);
    REQUIRE(context.lines.size() == 6);
    for (int i = 0; i < 4; ++i) CHECK(context.lines[i].thickness == 2);
    CHECK(context.lines[4].thickness == 1);
    CHECK(context.lines[5].thickness == 1);
    CHECK(context.lines[0].x0 > 100);
    CHECK(context.lines[1].y0 > 100);
    CHECK(context.lines[2].x0 < 100);
    CHECK(context.lines[3].y0 < 100);
    const auto offset = mg::json::parse("0.25");
    REQUIRE(ticks.setProperty("offset", offset.root()));
    context.lines.clear();
    ticks.drawCircular(graphics, {100,100}, 50, 0, 360, 0, 1);
    CHECK(context.lines.size() == 7);
}
