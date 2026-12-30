#pragma once

#include <chrono>
#include <string_view>

#include <multigauge/control/Action.h>
#include <multigauge/control/Result.h>

namespace mg {

namespace context { class Context; }
namespace graphics { class Graphics; }

/// @brief Borrowed identity of an installed gauge face, or empty IDs otherwise.
/// @note Views remain valid until the screen is destroyed or its face is replaced.
struct GaugeSelection {
    std::string_view packageId;
    std::string_view faceId;
};

class Screen {
public:
    //----------[ CTOR ]----------//

    virtual ~Screen() = default;

    //----------[ LIFECYCLE ]----------//

    /// Acquire resources before activation or restore them after suspension. False or an
    /// exception (on targets with exception catching enabled) rejects preparation.
    /// The context releases any partial resources.
    virtual bool prepare(context::Context& context) { return true; }
    /// Called exactly once after successful activation, never during restoration.
    virtual void onShow(context::Context& context) noexcept {}
    /// Idempotently release backend resources, retaining restorable definition/state.
    virtual void releaseResources() noexcept {}
    /// Called exactly once for each activated screen, possibly after suspension.
    /// Callbacks run on the context owner; they must not reenter screen or context mutation.
    virtual void onHide(context::Context& context) noexcept {}

    /// @brief Handles a navigation action from a bound control port.
    /// @return The result that the context manager should apply.
    virtual control::Result onControl(control::Action) {
        return control::Result::ignored();
    }

    /// @brief Returns the installed face identity without allocating.
    virtual GaugeSelection gaugeSelection() const noexcept { return {}; }

    virtual void update(context::Context& context, std::chrono::microseconds delta) = 0;
    virtual void draw(context::Context& context, graphics::Graphics& g) = 0;
};

}
