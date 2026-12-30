#include <multigauge/gauge/elements/Graph.h>
#include <multigauge/graphics/Graphics.h>
#include <multigauge/utils/Math.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace mg::gauge {
const Graph::TimeValue& Graph::sampleAt(std::size_t newestFirstIndex) const {
    auto index = memoryBegin_ + memorySize_ - 1 - newestFirstIndex;
    if (index >= valueMemory_.size()) index -= valueMemory_.size();
    return valueMemory_[index];
}

std::uint64_t Graph::timeAtX(
    int x,
    int left,
    int width,
    std::uint64_t currentTime,
    float windowMilliseconds
) const {
    const float position = static_cast<float>(x - left) / static_cast<float>(std::max(1, width));
    const auto offset = static_cast<std::uint64_t>(std::round(
        (1.0 - double(position)) * windowMilliseconds
    )) + static_cast<std::uint64_t>(std::max(0, bufferMilliseconds_));
    return currentTime > offset ? currentTime - offset : 0;
}

float Graph::valueAtTime(std::uint64_t time, std::size_t& cursor) const {
    if (memorySize_ == 0) return 0.0f;
    if (memorySize_ == 1) return sampleAt(0).value;

    const TimeValue& newest = sampleAt(0);
    const TimeValue& oldest = sampleAt(memorySize_ - 1);
    if (time >= newest.time) return newest.value;
    if (time <= oldest.time) return oldest.value;

    // Queries arrive from left to right. Advance through equal timestamps too,
    // preserving the newest-first search's choice at an exact sample time.
    while (cursor > 0 && sampleAt(cursor - 1).time <= time) --cursor;
    if (cursor == 0) return newest.value;
    const auto& newer = sampleAt(cursor - 1);
    const auto& older = sampleAt(cursor);
    const auto elapsed = newer.time - older.time;
    if (elapsed == 0) return newer.value;
    const float position = static_cast<float>(newer.time - time) / static_cast<float>(elapsed);
    return ::mg::utils::lerp(newer.value, older.value, position);
}

void Graph::draw(::mg::graphics::Graphics& g, const ::mg::Rect<float>& bounds) const {
    const auto b = bounds.toInt();
    if (seconds_ <= 0.0f || samplePx_ <= 0) return;

    const auto* frame = g.colorFrameToken().data();
    if (!frame || !frame->registry()) return;
    const float minimum = value_.minimumBase(*frame->registry());
    const float maximum = value_.maximumBase(*frame->registry());
    const auto currentTime = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(elapsed_).count()
    );
    const float windowMilliseconds = seconds_ * 1000.0f;

    if (backgroundColor_) {
        g.setPaint(backgroundColor_.get());
        g.drawRect(b);
    }

    if (graphColor_) {
        g.setPaint(graphColor_.get());
        std::size_t cursor = memorySize_ == 0 ? 0 : memorySize_ - 1;
        if (style_ == Style::Line) {
            bool havePrevious = false;
            int previousX = 0;
            int previousY = 0;
            for (int x = b.getLeft(); x <= b.getRight(); x += samplePx_) {
                const float sample = valueAtTime(timeAtX(
                    x, b.getLeft(), b.width, currentTime, windowMilliseconds
                ), cursor);
                const int y = ::mg::utils::mapf(sample, minimum, maximum, b.getBottom(), b.getTop());
                if (havePrevious) g.drawLine(previousX, previousY, x, y);
                previousX = x;
                previousY = y;
                havePrevious = true;
            }
        } else {
            for (int x = b.getLeft(); x <= b.getRight(); x += samplePx_) {
                const float sample = valueAtTime(timeAtX(
                    x, b.getLeft(), b.width, currentTime, windowMilliseconds
                ), cursor);
                const int y = ::mg::utils::mapf(sample, minimum, maximum, b.getBottom(), b.getTop());
                if (style_ == Style::Dots) {
                    if (y >= b.getTop() && y <= b.getBottom()) g.drawPixel(x, y);
                } else if (y <= b.getBottom()) {
                    g.drawRect({x, y, std::max(1, samplePx_), b.getBottom() - y});
                }
            }
        }
    }

    if (secondsColor_) {
        g.setPaint(secondsColor_.get());
        const float secondWidth = b.width / seconds_;
        const long adjusted = static_cast<long>(currentTime % 1000) - bufferMilliseconds_ % 1000;
        const float fraction = static_cast<float>(((adjusted % 1000) + 1000) % 1000) / 1000.0f;
        const int currentX = b.getRight() - static_cast<int>(std::lround(fraction * secondWidth));
        const int marks = static_cast<int>(std::min<double>(std::ceil(double(seconds_)) + 2,
            std::max(0, b.width) + 2.0));
        for (int index = 0; index < marks; ++index) {
            const int x = currentX - static_cast<int>(std::lround(index * secondWidth));
            if (x < b.getLeft()) break;
            g.drawLine(x, b.getBottom(), x, b.getBottom() + 3);
        }
    }

    if (borderColor_) {
        g.setPaint(nullptr, borderColor_.get());
        g.drawRect(b);
    }
}

void Graph::compactHistory() noexcept {
    if (memorySize_ < 3) return;
    const auto write = [&](std::size_t index, TimeValue value) {
        auto slot = memoryBegin_ + index;
        if (slot >= valueMemory_.size()) slot -= valueMemory_.size();
        valueMemory_[slot] = value;
    };
    // Keep both endpoints of the requested window, thin only interior samples.
    std::size_t kept = 1;
    for (std::size_t read = 2; read + 1 < memorySize_; read += 2)
        write(kept++, sampleAt(memorySize_ - 1 - read));
    const auto newest = sampleAt(0);
    write(kept++, newest);
    memorySize_ = kept;
}

void Graph::update(std::chrono::microseconds delta, const ValueRegistry& values) {
    elapsed_ += delta;
    const auto currentTime = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(elapsed_).count()
    );
    if (memorySize_ >= 2 && sampleAt(0).time == currentTime && sampleAt(1).time == currentTime) {
        auto newest = memoryBegin_ + memorySize_ - 1;
        if (newest >= valueMemory_.size()) newest -= valueMemory_.size();
        valueMemory_[newest].value = value_.valueBase(values);
        return;
    }
    if (memorySize_ == valueMemory_.size()) {
        const auto oldCapacity = valueMemory_.size();
        if (oldCapacity < maxSamples_) {
            const auto newCapacity = std::min(maxSamples_, oldCapacity == 0 ? std::size_t{8} : oldCapacity * 2);
            try {
                std::vector<TimeValue> expanded(newCapacity);
                for (std::size_t index = 0; index < memorySize_; ++index)
                    expanded[index] = sampleAt(memorySize_ - 1 - index);
                valueMemory_.swap(expanded);
                memoryBegin_ = 0;
            } catch (const std::bad_alloc&) {
                compactHistory();
                if (memorySize_ == valueMemory_.size()) return;
            }
        } else compactHistory();
    }
    auto next = memoryBegin_ + memorySize_;
    if (next >= valueMemory_.size()) next -= valueMemory_.size();
    valueMemory_[next] = {value_.valueBase(values), currentTime};
    ++memorySize_;

    // Keep the first expired sample for interpolation at the window boundary,
    // matching the previous newest-first vector's trimming behavior.
    while (memorySize_ > 1 && currentTime - sampleAt(memorySize_ - 2).time >
           seconds_ * 1000.0f + bufferMilliseconds_) {
        if (++memoryBegin_ == valueMemory_.size()) memoryBegin_ = 0;
        --memorySize_;
    }
}
} // namespace mg::gauge
