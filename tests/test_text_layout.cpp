#include <doctest/doctest.h>
#include <multigauge/graphics/Graphics.h>
#include "TextGraphicsContext.h"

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
