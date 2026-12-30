#include <doctest/doctest.h>

#include <multigauge/control/Manager.h>
#include <multigauge/Config.h>
#if MG_BUILD_EDITOR
#include <multigauge/editor/Manager.h>
#endif
#include <multigauge/graphics/GraphicsContext.h>
#include <multigauge/graphics/UserPalette.h>
#include "MemoryFileSystem.h"
#include <multigauge/navigation/Manager.h>
#include <multigauge/package/Manager.h>
#include <multigauge/screens/GaugeScreen.h>
#include <multigauge/screens/Screen.h>

#include <map>
#include <set>
#include <vector>

namespace {

using mg::test::MemoryFileSystem;

class NullGraphicsContext final : public mg::graphics::GraphicsContext {
public:
    void clear(mg::graphics::rgba) override {}
    void pixel(int, int, mg::graphics::rgba) override {}
    void line(int, int, int, int, mg::graphics::rgba, float) override {}
    void rect(int, int, int, int, mg::graphics::rgba) override {}
    void strokeRect(int, int, int, int, mg::graphics::rgba, float) override {}
    void roundRect(int, int, int, int, float, mg::graphics::rgba) override {}
    void roundRect(int, int, int, int, float, float, float, float, mg::graphics::rgba) override {}
    void strokeRoundRect(int, int, int, int, float, mg::graphics::rgba, float) override {}
    void strokeRoundRect(int, int, int, int, float, float, float, float, mg::graphics::rgba, float) override {}
    void circle(int, int, int, mg::graphics::rgba) override {}
    void strokeCircle(int, int, int, mg::graphics::rgba, float) override {}
    void ellipse(int, int, int, int, mg::graphics::rgba) override {}
    void strokeEllipse(int, int, int, int, mg::graphics::rgba, float) override {}
    void ring(int, int, int, int, mg::graphics::rgba) override {}
    void strokeRing(int, int, int, int, mg::graphics::rgba, float) override {}
    void arc(int, int, int, int, float, float, mg::graphics::rgba) override {}
    void strokeArc(int, int, int, int, float, float, mg::graphics::rgba, float) override {}
    void tri(int, int, int, int, int, int, mg::graphics::rgba) override {}
    void strokeTri(int, int, int, int, int, int, mg::graphics::rgba, float) override {}
    float getTextWidth(const char*, std::string, float, mg::graphics::FontWeight, mg::graphics::FontSlant) override { return 0.0F; }
    void drawText(const char*, int, int, std::string, float, mg::graphics::FontWeight, mg::graphics::FontSlant, mg::graphics::rgba, mg::Anchor) override {}
    mg::images::Image createNativeImage(const mg::graphics::rgba*, int, int) override { return {}; }
    void drawImage(const mg::images::Image&, int, int) override {}
    void drawImageRotated(const mg::images::Image&, int, int, float, int, int) override {}
    void drawImageScaled(const mg::images::Image&, int, int, float, float) override {}
    void drawImageTransformed(const mg::images::Image&, int, int, float, float, float, int, int) override {}
    void drawImageStretched(const mg::images::Image&, int, int, int, int) override {}
    void drawImageRegion(const mg::images::Image&, int, int, int, int, int, int, int, int) override {}
    void clip(int, int, int, int) override {}
    void clearClip() override {}
};

class ControlScreen final : public mg::Screen {
public:
    mg::control::Result onControl(mg::control::Action action) override {
        received = action;
        return result;
    }
    void update(mg::context::Context&, std::chrono::microseconds) override {}
    void draw(mg::context::Context&, mg::graphics::Graphics&) override {}

    mg::control::Action received = mg::control::Action::Next;
    mg::control::Result result = mg::control::Result::handled();
};

struct ControlFixture {
    MemoryFileSystem fs;
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    mg::graphics::UserPalette palette;
    mg::package::Manager packages{fs, "/multigauge", valueRegistry};
#if MG_BUILD_EDITOR
    mg::editor::Manager editors{valueRegistry};
    mg::context::Manager contexts{fs, "/multigauge", palette, valueRegistry, unitPreferences};
    mg::navigation::Manager navigation{contexts, packages, valueRegistry, editors};
#else
    mg::context::Manager contexts{fs, "/multigauge", palette, valueRegistry, unitPreferences};
    mg::navigation::Manager navigation{contexts, packages, valueRegistry};
#endif
    mg::control::Manager controls{fs, "/multigauge", navigation};
};

TEST_CASE("controls persist bindings for fixed slots") {
    ControlFixture fixture;
    REQUIRE(fixture.controls.load());
    CHECK_FALSE(fixture.controls.bind(mg::control::Manager::MaxPorts, mg::control::Action::Next));
    if (mg::control::Manager::MaxPorts == 0) return;

    REQUIRE(fixture.controls.bind(0, mg::control::Action::Next));
    REQUIRE(fixture.controls.save());

    mg::control::Manager restored{fixture.fs, "/multigauge", fixture.navigation};
    REQUIRE(restored.load());
    std::vector<mg::control::Binding> bindings;
    restored.listBindings(bindings);
    REQUIRE(bindings.size() == 1);
    CHECK(bindings[0].portIndex == 0);
    CHECK(bindings[0].action == mg::control::Action::Next);
    CHECK(restored.portCount() == mg::control::Manager::MaxPorts);
}

TEST_CASE("controls deliver navigation actions only from bound slots") {
    if (mg::control::Manager::MaxPorts < 2) return;

    NullGraphicsContext graphics;
    ControlFixture fixture;
    const mg::ContextId contextId = fixture.contexts.add(graphics);
    REQUIRE(contextId.valid());

    auto screen = std::make_unique<ControlScreen>();
    ControlScreen* screenView = screen.get();
    REQUIRE(fixture.contexts.setScreen(contextId, std::move(screen)));

    REQUIRE(fixture.controls.bind(1, mg::control::Action::Select));
    CHECK(fixture.controls.trigger(contextId, 1).type ==
          mg::control::Result::Type::Handled);
    CHECK(screenView->received == mg::control::Action::Select);
    CHECK(fixture.controls.trigger(contextId, mg::control::Manager::MaxPorts).type ==
          mg::control::Result::Type::Ignored);
}

TEST_CASE("next and previous cycle the target gauge package faces") {
    if (mg::control::Manager::MaxPorts < 3) return;

    NullGraphicsContext graphics;
    ControlFixture fixture;
    REQUIRE(fixture.packages.importPackage(R"({
        "name":"Daily Driver",
        "author":"Multigauge",
        "description":"",
        "faces":[
            {"name":"Tachometer","face":{}},
            {"name":"Speedometer","face":{}}
        ]
    })").ok);

    const mg::ContextId contextId = fixture.contexts.add(graphics);
    REQUIRE(fixture.navigation.showGauge(contextId, "daily-driver", "tachometer"));
    REQUIRE(fixture.controls.bind(2, mg::control::Action::Next));
    CHECK(fixture.controls.trigger(contextId, 2).type ==
          mg::control::Result::Type::NextFace);
    auto* screen = fixture.contexts.getScreen(contextId);
    REQUIRE(screen);
    CHECK(screen->gaugeSelection().packageId == "daily-driver");
    CHECK(screen->gaugeSelection().faceId == "speedometer");

    REQUIRE(fixture.controls.bind(2, mg::control::Action::Previous));
    CHECK(fixture.controls.trigger(contextId, 2).type ==
          mg::control::Result::Type::PreviousFace);
    screen = fixture.contexts.getScreen(contextId);
    REQUIRE(screen);
    CHECK(screen->gaugeSelection().faceId == "tachometer");
}

TEST_CASE("face cycling ignores non-gauge screens and gauges without installed identities") {
    NullGraphicsContext graphics;
    ControlFixture fixture;
    const auto contextId = fixture.contexts.add(graphics);
    REQUIRE(contextId.valid());
    CHECK(fixture.navigation.handleControl(contextId, mg::control::Action::Next).type ==
          mg::control::Result::Type::Ignored);

    auto screen = std::make_unique<ControlScreen>();
    auto* view = screen.get();
    CHECK(view->gaugeSelection().packageId.empty());
    CHECK(view->gaugeSelection().faceId.empty());
    REQUIRE(fixture.contexts.setScreen(contextId, std::move(screen)));
    for (const auto result : {mg::control::Result::nextFace(), mg::control::Result::previousFace()}) {
        view->result = result;
        CHECK(fixture.navigation.handleControl(contextId, mg::control::Action::Next).type ==
              mg::control::Result::Type::Ignored);
        CHECK(fixture.contexts.getScreen(contextId) == view);
    }

    REQUIRE(fixture.navigation.showGauge(contextId, "{}"));
    CHECK(fixture.contexts.getScreen(contextId)->gaugeSelection().packageId.empty());
    CHECK(fixture.navigation.handleControl(contextId, mg::control::Action::Next).type ==
          mg::control::Result::Type::Ignored);
    CHECK(fixture.navigation.handleControl(contextId, mg::control::Action::Previous).type ==
          mg::control::Result::Type::Ignored);
}

TEST_CASE("select on a gauge screen returns an open-menu result") {
    if (mg::control::Manager::MaxPorts < 4) return;

    NullGraphicsContext graphics;
    ControlFixture fixture;
    const mg::ContextId contextId = fixture.contexts.add(graphics);
    REQUIRE(fixture.navigation.showGauge(contextId, "{}"));
    REQUIRE(fixture.controls.bind(3, mg::control::Action::Select));

    CHECK(fixture.controls.trigger(contextId, 3).type ==
          mg::control::Result::Type::OpenMenu);
}

} // namespace
