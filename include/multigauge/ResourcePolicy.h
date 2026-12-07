#pragma once
#include <cstddef>
#include <limits>

#ifndef MG_GAUGE_MAX_LAYOUT_ELEMENTS
#define MG_GAUGE_MAX_LAYOUT_ELEMENTS 64
#endif

namespace mg {
/// Runtime admission limits; copied by managers/faces, never serialized.
/// Hosts may raise limits for more capable hardware. Counts include all uses,
/// not merely unique assets. Byte budgets do not guarantee heap availability.
struct ResourcePolicy {
    std::size_t maxDocumentBytes = 256 * 1024;
    std::size_t maxJsonDepth = 128;
    std::size_t maxElements = MG_GAUGE_MAX_LAYOUT_ELEMENTS;
    std::size_t maxTreeDepth = 32;
    std::size_t maxTickWork = 65536;
    std::size_t maxGraphSamples = 4096;
    std::size_t maxImageDecodeBytes = std::numeric_limits<std::size_t>::max();
    std::size_t maxNativeImageBytes = std::numeric_limits<std::size_t>::max();
    static ResourcePolicy embedded() noexcept {
        ResourcePolicy policy;
        policy.maxJsonDepth = 48;
        policy.maxTreeDepth = 16;
        policy.maxTickWork = 16384;
        policy.maxNativeImageBytes = 512 * 1024;
        return policy;
    }
};
}
