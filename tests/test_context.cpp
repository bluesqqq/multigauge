#include <doctest/doctest.h>

#include "MemoryFileSystem.h"
#include "TextGraphicsContext.h"

#include <multigauge/context/Manager.h>
#include <multigauge/graphics/UserPalette.h>
#include <multigauge/screens/Screen.h>
#include <multigauge/Runtime.h>

#include <array>
#include <cstdint>
#include <new>
#include <string_view>
#include <type_traits>

namespace {

static_assert(!std::is_move_constructible_v<mg::context::Context>);
static_assert(!std::is_move_assignable_v<mg::context::Context>);

class AddressScreen final : public mg::Screen {
public:
    std::uintptr_t preparedAddress = 0;
    std::uintptr_t drawnAddress = 0;
    unsigned draws = 0;

    bool prepare(mg::context::Context& context) override {
        preparedAddress = reinterpret_cast<std::uintptr_t>(&context);
        return true;
    }
    void update(mg::context::Context&, std::chrono::microseconds) override {}
    void draw(mg::context::Context& context, mg::graphics::Graphics&) override {
        drawnAddress = reinterpret_cast<std::uintptr_t>(&context);
        ++draws;
    }
};

}

namespace {

struct ScreenTrace {
    std::array<char, 128> events{};
    std::size_t length = 0;
    int resources = 0;
    bool callbacksSawActiveScreen = true;

    void add(char name, char event) noexcept {
        events[length++] = name;
        events[length++] = event;
    }
    std::string_view view() const { return {events.data(), length}; }
};

class TrackedScreen final : public mg::Screen {
public:
    enum class Preparation { Succeed, Reject, OutOfMemory };
    TrackedScreen(ScreenTrace& trace, char name) : trace(trace), name(name) {}
    ~TrackedScreen() override { trace.add(name, 'D'); }

    bool prepare(mg::context::Context&) override {
        trace.add(name, 'P');
        ownsResource = true;
        ++trace.resources;
        if (preparation == Preparation::OutOfMemory) throw std::bad_alloc{};
        return preparation == Preparation::Succeed;
    }
    void onShow(mg::context::Context& ctx) noexcept override {
        trace.add(name, 'S');
        trace.callbacksSawActiveScreen &= ctx.getScreen() == this;
    }
    void onHide(mg::context::Context& ctx) noexcept override {
        trace.add(name, 'H');
        trace.callbacksSawActiveScreen &= ctx.getScreen() == this;
    }
    void releaseResources() noexcept override {
        trace.add(name, 'R');
        if (ownsResource) --trace.resources;
        ownsResource = false;
    }
    void update(mg::context::Context&, std::chrono::microseconds) override {}
    void draw(mg::context::Context&, mg::graphics::Graphics&) override {}

    Preparation preparation = Preparation::Succeed;
private:
    ScreenTrace& trace;
    char name;
    bool ownsResource = false;
};

}

TEST_CASE("screen replacement suspends resources and activates each successful candidate once") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    mg::test::MemoryFileSystem fs;
    mg::graphics::UserPalette palette;
    TextGraphicsContext graphics;
    ScreenTrace trace;
    {
        mg::context::Context context(graphics, fs, "/data", palette, valueRegistry, unitPreferences);
        REQUIRE(context.setScreen(std::make_unique<TrackedScreen>(trace, 'A')));
        CHECK_FALSE(context.setScreen(nullptr));
        CHECK(trace.view() == "APAS");
        REQUIRE(context.setScreen(std::make_unique<TrackedScreen>(trace, 'B')));
        CHECK(trace.view() == "APASARBPAHADBS");
        CHECK(trace.resources == 1);
        CHECK(trace.callbacksSawActiveScreen);
    }
    CHECK(trace.view() == "APASARBPAHADBSBHBRBD");
    CHECK(trace.resources == 0);
}

TEST_CASE("failed candidates release partial resources and restore without activating twice") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    mg::test::MemoryFileSystem fs;
    mg::graphics::UserPalette palette;
    struct Graphics : TextGraphicsContext {
        int clears = 0;
        void clear(mg::graphics::rgba) override { ++clears; }
    } graphics;
    ScreenTrace trace;
    mg::context::Context context(graphics, fs, "/data", palette, valueRegistry, unitPreferences);
    auto old = std::make_unique<TrackedScreen>(trace, 'A');
    auto* previous = old.get();
    REQUIRE(context.setScreen(std::move(old)));

    auto rejected = std::make_unique<TrackedScreen>(trace, 'B');
    rejected->preparation = TrackedScreen::Preparation::Reject;
    CHECK_FALSE(context.setScreen(std::move(rejected)));
    CHECK(context.getScreen() == previous);
    CHECK(trace.view() == "APASARBPBRBDAP");
    CHECK(trace.resources == 1);

    // The default Emscripten build does not catch C++ exceptions. Its false-return
    // paths are exercised here, while native builds also inject thrown allocation failures.
#ifndef __EMSCRIPTEN__
    trace.length = 0;
    auto outOfMemory = std::make_unique<TrackedScreen>(trace, 'C');
    outOfMemory->preparation = TrackedScreen::Preparation::OutOfMemory;
    CHECK_FALSE(context.setScreen(std::move(outOfMemory)));
    CHECK(context.getScreen() == previous);
    CHECK(trace.view() == "ARCPCRCDAP");
    CHECK(trace.resources == 1);
#endif

    trace.length = 0;
    previous->preparation = TrackedScreen::Preparation::Reject;
    auto failed = std::make_unique<TrackedScreen>(trace, 'D');
    failed->preparation = TrackedScreen::Preparation::Reject;
    CHECK_FALSE(context.setScreen(std::move(failed)));
    CHECK(context.getScreen() == nullptr);
    CHECK(trace.view() == "ARDPDRDDAPAHARAD");
    CHECK(trace.resources == 0);
    CHECK(trace.callbacksSawActiveScreen);
    context.clearScreen();
    context.frame({}, {});
    CHECK(graphics.clears == 1);
}

TEST_CASE("context removal, manager clear and destruction deactivate only their owned screens") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    mg::test::MemoryFileSystem fs;
    mg::graphics::UserPalette palette;
    std::array<TextGraphicsContext, 3> graphics;
    ScreenTrace trace;
    {
        mg::context::Manager manager(fs, "/data", palette, valueRegistry, unitPreferences);
        const auto a = manager.add(graphics[0]);
        const auto b = manager.add(graphics[1]);
        const auto c = manager.add(graphics[2]);
        REQUIRE(manager.setScreen(a, std::make_unique<TrackedScreen>(trace, 'A')));
        REQUIRE(manager.setScreen(b, std::make_unique<TrackedScreen>(trace, 'B')));
        REQUIRE(manager.setScreen(c, std::make_unique<TrackedScreen>(trace, 'C')));
        REQUIRE(manager.remove(a));
        CHECK(trace.view() == "APASBPBSCPCSAHARAD");
        CHECK(trace.resources == 2);
        REQUIRE(manager.clearScreen(b));
        REQUIRE(manager.clearScreen(b));
        CHECK(trace.resources == 1);
        CHECK(manager.hasScreen(c));
        manager.clear();
        CHECK(trace.resources == 0);
        CHECK(trace.view() == "APASBPBSCPCSAHARADBHBRBDCHCRCD");
        const auto d = manager.add(graphics[0]);
        REQUIRE(manager.setScreen(d, std::make_unique<TrackedScreen>(trace, 'D')));
    }
    CHECK(trace.resources == 0);
    CHECK(trace.callbacksSawActiveScreen);
    CHECK(trace.view() == "APASBPBSCPCSAHARADBHBRBDCHCRCDDPDSDHDRDD");
}

TEST_CASE("runtime shutdown and destruction deactivate active screens once") {
    class Clock final : public mg::io::Time {
    public:
        std::chrono::microseconds elapsed() const override { return {}; }
    } clock;
    mg::test::MemoryFileSystem fs;
    TextGraphicsContext graphics;
    ScreenTrace trace;
    {
        mg::Runtime runtime(fs, clock);
        REQUIRE(runtime.init());
        REQUIRE(runtime.contexts().setScreen(runtime.contexts().add(graphics), std::make_unique<TrackedScreen>(trace, 'A')));
        runtime.shutdown();
        runtime.shutdown();
        CHECK(trace.view() == "APASAHARAD");
        REQUIRE(runtime.init());
        REQUIRE(runtime.contexts().setScreen(runtime.contexts().add(graphics), std::make_unique<TrackedScreen>(trace, 'B')));
    }
    CHECK(trace.view() == "APASAHARADBPBSBHBRBD");
    CHECK(trace.resources == 0);
    CHECK(trace.callbacksSawActiveScreen);
}

TEST_CASE("render contexts keep their addresses and screens through pool growth and removal") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    mg::test::MemoryFileSystem fs;
    mg::graphics::UserPalette palette;
    std::array<TextGraphicsContext, 12> graphics;
    mg::context::Manager manager(fs, "/data", palette, valueRegistry, unitPreferences);
    std::array<mg::ContextId, graphics.size()> ids;
    std::array<AddressScreen*, graphics.size()> screens;

    for (std::size_t i = 0; i < graphics.size(); ++i) {
        ids[i] = manager.add(graphics[i]);
        REQUIRE(ids[i].valid());
        auto screen = std::make_unique<AddressScreen>();
        screens[i] = screen.get();
        REQUIRE(manager.setScreen(ids[i], std::move(screen)));
    }
    CHECK_FALSE(manager.add(graphics[0]).valid());
    CHECK(manager.count() == graphics.size());
    REQUIRE(manager.remove(ids[0])); // The pool moves the last slot into the gap.
    REQUIRE(manager.remove(ids[4]));
    const auto replacement = manager.add(graphics[0]);
    CHECK(replacement.valid());
    CHECK(replacement != ids[0]);
    CHECK_FALSE(manager.has(ids[0]));

    manager.frame({}, {});
    for (std::size_t i = 0; i < screens.size(); ++i) {
        if (i == 0 || i == 4) continue;
        REQUIRE(manager.getScreen(ids[i]) == screens[i]);
        CHECK(screens[i]->drawnAddress == screens[i]->preparedAddress);
        CHECK(screens[i]->draws == 1);
    }
    manager.clear();
    CHECK(manager.count() == 0);
    CHECK_FALSE(manager.has(replacement));
    CHECK(manager.add(graphics[0]).valid());
}
