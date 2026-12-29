#pragma once

#include <clay.h>

#include <cstdint>
#include <vector>

namespace mg::test {

// An independent Clay context used to observe selection across GaugeFace calls.
class ClayTestContext {
public:
    ClayTestContext() : previous_(Clay_GetCurrentContext()) {
        Clay_SetCurrentContext(nullptr);
        Clay_SetMaxElementCount(8);
        Clay_SetMaxMeasureTextCacheWordCount(16);
        memory_.resize(Clay_MinMemorySize());
        context = Clay_Initialize(
            Clay_CreateArenaWithCapacityAndMemory(memory_.size(), memory_.data()), {}, {});
    }

    ~ClayTestContext() { Clay_SetCurrentContext(previous_); }

    ClayTestContext(const ClayTestContext&) = delete;
    ClayTestContext& operator=(const ClayTestContext&) = delete;

    Clay_Context* context = nullptr;

private:
    Clay_Context* previous_;
    std::vector<std::uint8_t> memory_;
};

} // namespace mg::test
