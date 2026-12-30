#pragma once

#include <chrono>
#include <cmath>
#include <limits>
#include <cstdint>
#include <multigauge/gauge/Element.h>
#include <multigauge/graphics/colors/Color.h>
#include <multigauge/value/ValueView.h>
#include <vector>

namespace mg::gauge {
/// @brief Draws a scrolling graph element.
class Graph final : public Element {
    MG_EDITOR_NAME("Graph")
    MG_TYPE_ID("graph")
public:
    /// @brief Creates a graph element.
    Graph() : Element(staticTypeId()) {}
    bool configureResources(const ResourcePolicy& policy, std::size_t&, const ValueRegistry*) override {
        maxSamples_ = policy.maxGraphSamples;
        return maxSamples_ >= 4 && std::isfinite(seconds_) && seconds_ > 0 &&
            double(seconds_) <= double(std::numeric_limits<std::int64_t>::max()) / 1000000.0;
    }
    /// Current retained sample count, for diagnostics.
    std::size_t sampleCount() const noexcept { return memorySize_; }

    /// @brief Draws the graph in its layout bounds.
    void draw(::mg::graphics::Graphics&, const ::mg::Rect<float>&) const override;

    /// @brief Advances the graph state.
    void update(std::chrono::microseconds, const ValueRegistry& values) override;

private:
    float seconds_ = 1.0f;
    int bufferMilliseconds_ = 0;
    int samplePx_ = 10;
    ::mg::graphics::OwnedColor backgroundColor_, secondsColor_, graphColor_, borderColor_;
    ::mg::ValueView value_;

    struct TimeValue {
        float value;
        std::uint64_t time;
    };

    enum class Style { Line, Bars, Dots };

    std::vector<TimeValue> valueMemory_;
    // Active samples occupy a circular range, oldest first. Retain capacity
    // across updates; grow only when the current time window needs more slots.
    std::size_t maxSamples_ = ResourcePolicy{}.maxGraphSamples;
    void compactHistory() noexcept;
    std::size_t memoryBegin_ = 0;
    std::size_t memorySize_ = 0;
    std::chrono::microseconds elapsed_{};
    Style style_ = Style::Bars;

    std::uint64_t timeAtX(
        int x,
        int left,
        int width,
        std::uint64_t currentTime,
        float windowMilliseconds
    ) const;
    // Cursor is an oldest-side index, advanced toward newer samples as time increases.
    float valueAtTime(std::uint64_t time, std::size_t& cursor) const;
    const TimeValue& sampleAt(std::size_t newestFirstIndex) const;

    MG_PROPS_PARENT(Element)
    MG_PROPS_BEGIN()
        MG_PROP(seconds_, "seconds")
        MG_PROP(backgroundColor_, "bgColor")
        MG_PROP(secondsColor_, "secondsColor")
        MG_PROP(graphColor_, "graphColor")
        MG_PROP(borderColor_, "borderColor")
        MG_PROP(value_, "value")
    MG_PROPS_END()

#if MG_BUILD_EDITOR
    MG_INSPECTOR_BEGIN()
        MG_SECTION("Graph", {
            MG_PROPERTY("seconds", "Window (seconds)", widget::number);
            MG_INCLUDE("value");
        });
        MG_SECTION("Colors", {
            MG_PROPERTY("bgColor", "Background", widget::color);
            MG_PROPERTY("secondsColor", "Time Labels", widget::color);
            MG_PROPERTY("graphColor", "Graph", widget::color);
            MG_PROPERTY("borderColor", "Border", widget::color);
        });
        MG_INCLUDE("layout");
    MG_INSPECTOR_END()
#endif
};
} // namespace mg::gauge
