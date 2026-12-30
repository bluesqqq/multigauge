#include <doctest/doctest.h>

#include "MemoryFileSystem.h"
#include "TextGraphicsContext.h"

#include <multigauge/context/Manager.h>
#include <multigauge/graphics/UserPalette.h>
#include <multigauge/screens/Screen.h>

#include <array>
#include <cstdint>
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

TEST_CASE("render contexts keep their addresses and screens through pool growth and removal") {
    mg::test::MemoryFileSystem fs;
    mg::graphics::UserPalette palette;
    std::array<TextGraphicsContext, 12> graphics;
    mg::context::Manager manager(fs, "/data", palette);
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
