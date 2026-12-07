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

    virtual void onShow(context::Context& context) {};
    /// Prepare before activation. Existing screen types retain onShow behavior.
    virtual bool prepare(context::Context& context) { onShow(context); return true; }
    /// Suspend backend resources without discarding restorable definition/state.
    virtual void releaseResources() noexcept {}
    virtual void onHide(context::Context& context) {};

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
