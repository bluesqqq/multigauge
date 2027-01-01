#include "ClayTestContext.h"
#include "MemoryFileSystem.h"
#include "ProviderLifetimeFixture.h"
#include "RuntimeFaultFixture.h"
#include "TextGraphicsContext.h"
#include <multigauge/context/Manager.h>
#include <multigauge/graphics/UserPalette.h>
#include <multigauge/gauge/GaugeFace.h>
#include <multigauge/container/GenerationalHandle.h>
#include <multigauge/container/HandlePool.h>
#include <multigauge/json/Json.h>
#include <multigauge/text/TextBuffer.h>
#include <multigauge/graphics/image/ImageDecoder.h>

#include <cstdlib>
#include <cstdio>
#include <new>
#include <memory>

namespace {
bool failLargeAllocation = false;
int failAfter = -1;
bool allocationFailed = false;
int liveAllocations = 0;
int largeAllocations = 0;
}

void* operator new(std::size_t size) {
    if (failAfter == 0) { allocationFailed = true; throw std::bad_alloc{}; }
    if (failAfter > 0) --failAfter;
    if (size >= 4096) ++largeAllocations;
    if (failLargeAllocation && size >= 4096) throw std::bad_alloc{};
    if (void* memory = std::malloc(size ? size : 1)) {
        ++liveAllocations;
        return memory;
    }
    throw std::bad_alloc{};
}
void operator delete(void* memory) noexcept {
    if (memory) { --liveAllocations; std::free(memory); }
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete[](void* memory) noexcept { ::operator delete(memory); }
void operator delete(void* memory, std::size_t) noexcept { ::operator delete(memory); }
void operator delete[](void* memory, std::size_t) noexcept { ::operator delete(memory); }

namespace {

struct PoolValue {
    explicit PoolValue(int number) : value(std::make_unique<int>(number)) {}
    std::unique_ptr<int> value;
};

using PoolHandle = mg::GenerationalHandle<struct PoolTag>;
using Pool = mg::HandlePool<PoolValue, PoolHandle>;

bool clayConstructionFailure() {
    mg::ValueRegistry valueRegistry;
    mg::test::ClayTestContext external;
    if (!external.context) return false;
    bool caught = false;
    failLargeAllocation = true;
    try {
        mg::gauge::GaugeFace face;
    } catch (const std::bad_alloc&) {
        caught = true;
    }
    failLargeAllocation = false;
    if (!caught || Clay_GetCurrentContext() != external.context) return false;
    {
        mg::gauge::GaugeFace face;
        if (Clay_GetCurrentContext() != external.context) return false;
        face.update(std::chrono::milliseconds(16), valueRegistry);
        if (Clay_GetCurrentContext() != external.context) return false;
    }
    return Clay_GetCurrentContext() == external.context &&
           Clay_GetMaxElementCount() == 8 &&
           Clay_GetMaxMeasureTextCacheWordCount() == 16;
}

bool providerRegistrationFailures(bool storedConfig) {
    mg::ValueRegistry valueRegistry;
    constexpr auto candidateId = "candidate-provider-identifier";
    constexpr auto survivorId = "surviving-provider-identifier";
    unsigned failures = 0;
    for (int allocation = 0; allocation < 32; ++allocation) {
        mg::test::MemoryFileSystem fs;
        if (storedConfig && !fs.writeText("/telemetry/sensors.json",
            R"({"version":1,"userValues":[],"providers":[{"id":"candidate-provider-identifier","type":"observed-provider-type","enabled":true,"config":{"mode":42}}],"bindings":[]})")) return false;

        mg::test::ProviderProbe surviving, candidateProbe;
        mg::sensor::Manager manager(fs, "/telemetry", valueRegistry);
        if (!manager.load()) return false;
        auto survivor = std::make_unique<mg::test::ObservedProvider>(manager, surviving, survivorId, "rpm");
        const auto* survivorView = survivor.get();
        if (!manager.registerProvider(std::move(survivor)) || !manager.save()) return false;
        const auto saved = fs.files.at("/telemetry/sensors.json");

        auto candidate = std::make_unique<mg::test::ObservedProvider>(manager, candidateProbe, candidateId, "speed");
        candidate->allocateOnLoad = true;
        bool registered = false;
        failAfter = allocation;
        try {
            registered = manager.registerProvider(std::move(candidate));
        } catch (const std::bad_alloc&) {}
        failAfter = -1;

        if (!registered) {
            ++failures;
            if (candidateProbe.destructions != 1 || !candidateProbe.unindexedBeforeDestruction ||
                manager.findProvider(candidateId) || manager.findSensor(candidateId, "speed") ||
                manager.findProvider(survivorId) != survivorView ||
                manager.findSensor(survivorId, "rpm") != survivorView->sensorAt(0) ||
                surviving.destructions != 0) return false;
            const auto config = manager.providerConfiguration(candidateId);
            if (config.ok != storedConfig) return false;
            if (storedConfig) {
                std::int64_t mode = 0;
                if (!config.data.root().member("mode").read(mode) || mode != 42) return false;
            }
            if (!manager.save() || fs.files.at("/telemetry/sensors.json") != saved) return false;

            auto retry = std::make_unique<mg::test::ObservedProvider>(manager, candidateProbe, candidateId, "speed");
            retry->allocateOnLoad = true;
            const auto* retryView = retry.get();
            if (!manager.registerProvider(std::move(retry)) || retryView->mode != (storedConfig ? 42 : 0)) return false;
        }

        if (!manager.findProvider(candidateId) || !manager.findSensor(candidateId, "speed") ||
            !manager.providerConfiguration(candidateId).ok) return false;
        failAfter = 0;
        const bool removed = manager.unregisterProvider(candidateId);
        manager.clearProviders();
        failAfter = -1;
        if (!removed || candidateProbe.destructions != (registered ? 1u : 2u) ||
            !candidateProbe.unindexedBeforeDestruction || surviving.destructions != 1 ||
            !surviving.unindexedBeforeDestruction || manager.findProvider(survivorId) ||
            !manager.providerConfiguration(candidateId).ok) return false;
        if (registered) return failures >= (storedConfig ? 2u : 5u);
    }
    return false;
}

bool poolInsertionFailures(bool reuse) {
    int failures = 0;
    for (int allocation = 0; allocation < 32; ++allocation) {
        Pool pool;
        PoolHandle survivor;
        PoolHandle removed;
        if (reuse) {
            survivor = pool.emplace(10);
            removed = pool.emplace(20);
            if (!pool.remove(removed)) return false;
        }
        PoolHandle added;
        failAfter = allocation;
        try {
            added = pool.emplace(30);
        } catch (const std::bad_alloc&) {
            ++failures;
        }
        failAfter = -1;

        const bool inserted = added.valid();
        if (!inserted) {
            if (pool.size() != (reuse ? 1u : 0u)) return false;
            if (pool.exists(removed)) return false;
            if (reuse && (!pool.get(survivor) || *pool.get(survivor)->value != 10)) return false;
            added = pool.emplace(30);
        }
        if (!added.valid() || pool.size() != (reuse ? 2u : 1u)) return false;
        if (reuse && (added.slot() != removed.slot() || added == removed)) return false;
        if (!pool.get(added) || *pool.get(added)->value != 30 || pool.exists(removed)) return false;
        int sum = 0;
        for (const auto& entry : pool) sum += *entry.value;
        if (sum != (reuse ? 40 : 30)) return false;

        failAfter = 0;
        const bool removedAdded = pool.remove(added);
        if (reuse && (!pool.get(survivor) || *pool.get(survivor)->value != 10)) {
            failAfter = -1;
            return false;
        }
        pool.clear();
        failAfter = -1;
        if (!removedAdded || !pool.empty() || pool.exists(added) || pool.exists(survivor)) return false;
        if (inserted) return failures >= (reuse ? 1 : 4);
    }
    return false;
}

bool contextRegistrationFailures() {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    unsigned failures = 0;
    for (int allocation = 0; allocation < 32; ++allocation) {
        mg::test::MemoryFileSystem fs;
        mg::graphics::UserPalette palette;
        TextGraphicsContext first, second;
        const int before = liveAllocations;
        bool inserted = false;
        {
            mg::context::Manager manager(fs, "/long-runtime-storage-root", palette, valueRegistry, unitPreferences);
            const auto survivor = manager.add(first);
            if (!survivor.valid()) return false;
            failAfter = allocation;
            auto added = manager.add(second);
            failAfter = -1;
            inserted = added.valid();
            if (!inserted) {
                ++failures;
                if (manager.count() != 1 || !manager.has(survivor)) return false;
                added = manager.add(second);
            }
            if (!added.valid() || manager.count() != 2 || !manager.has(survivor) ||
                !manager.has(added) || manager.add(second).valid()) return false;
            if (!manager.remove(added) || !manager.has(survivor)) return false;
        }
        if (liveAllocations != before) return false;
        if (inserted) {
            std::printf("Context object size: %zu bytes; registration failure checkpoints: %u\n",
                        sizeof(mg::context::Context), failures);
            return failures >= 2;
        }
    }
    return false;
}

bool runtimeInitializationFailures() {
    unsigned rejected = 0;
    unsigned recoverable = 0;
    for (int point = 0; point < 512; ++point) {
        const int outside = liveAllocations;
        bool reachedEnd = false;
        {
            mg::test::MemoryFileSystem fs;
            if (!mg::test::seedRuntimeDocuments(fs)) return false;
            mg::test::RuntimeFaultClock clock;
            mg::Runtime runtime(fs, clock, {.dataRoot = mg::test::RuntimeFaultRoot});
            const int before = liveAllocations;
            failAfter = point;
            allocationFailed = false;
            const bool initialized = runtime.init();
            reachedEnd = !allocationFailed;
            failAfter = -1;
            if (runtime.initialized() != initialized) return false;
            if (!initialized) {
                ++rejected;
                // These failure paths only read the fixture's persisted files.
                // All partially constructed state must have been released now.
                if (liveAllocations != before) return false;
                runtime.frame();
                if (!runtime.init()) return false;
            } else if (!reachedEnd) {
                ++recoverable; // Derived cache writes can fail with usable state.
            }
            if (!runtime.values().resolve("durable").valid() || runtime.contexts().count() != 0) return false;
            runtime.shutdown();
            runtime.shutdown();
        }
        if (liveAllocations != outside) return false;
        if (reachedEnd) {
            std::printf("Runtime size: %zu bytes; init allocation checkpoints: %d; rejected=%u recoverable=%u\n",
                        sizeof(mg::Runtime), point, rejected, recoverable);
            return rejected > 0;
        }
    }
    return false;
}

} // namespace

int main() {
    const mg::graphics::rgba color(1, 10, 255, 0);
    failAfter = 0;
    const auto text = color.toHex();
    failAfter = -1;
    if (std::string_view(text.data()) != "#010AFF00") return 1;
    if (!clayConstructionFailure()) {
        std::fprintf(stderr, "Clay context was not restored after face construction failure\n");
        return 1;
    }
    if (!providerRegistrationFailures(false) || !providerRegistrationFailures(true)) {
        std::fprintf(stderr, "Provider registration failure damaged owned or persisted state\n");
        return 1;
    }
    if (!poolInsertionFailures(false) || !poolInsertionFailures(true)) {
        std::fprintf(stderr, "Handle pool insertion failure damaged membership or invalidation\n");
        return 1;
    }
    if (!contextRegistrationFailures()) {
        std::fprintf(stderr, "Context registration failure damaged the manager or leaked resources\n");
        return 1;
    }
    if (!runtimeInitializationFailures()) {
        std::fprintf(stderr, "Runtime initialization allocation failure leaked state or could not retry\n");
        return 1;
    }
    // Construct the fixture before injection. Small standard-library debug
    // bookkeeping is deliberately excluded: fail the owned input payload.
    const std::string input = "{\"text\":\"" + std::string(4096, 'x') + "\"}";
    const int before = liveAllocations;
    bool caught = false;
    failLargeAllocation = true;
    try { auto document = mg::json::parse(input); }
    catch (const std::bad_alloc&) { caught = true; }
    failLargeAllocation = false;
    if (!caught || liveAllocations != before) {
        std::fprintf(stderr, "JSON input allocation failure leaked resources or was not exercised\n");
        return 1;
    }
    if (!mg::json::parse(input).valid()) return 1;
    std::string output;
    mg::text::TextBuffer buffer(output);
    failLargeAllocation = true;
    const bool appended = buffer.append(input);
    failLargeAllocation = false;
    if (appended || buffer.ok() || !output.empty()) return 1;
    buffer.clear();
    if (!buffer.append(std::string_view(input).substr(0, 4095))) return 1;
    while (output.size() < output.capacity()) if (!buffer.append('x')) return 1;
    failLargeAllocation = true;
    const bool appendedChar = buffer.append('x');
    failLargeAllocation = false;
    if (appendedChar || buffer.ok()) return 1;
    buffer.clear();
    if (!buffer.append("recovered") || !buffer.ok()) return 1;

    const std::vector<unsigned char> pixels(64 * 64 * 4, 128);
    std::vector<unsigned char> png;
    if (lodepng::encode(png, pixels, 64, 64) != 0) return 1;
    {
        mg::images::ImageInfo image;
        largeAllocations = 0;
        if (!mg::images::decodeImage(png.data(), png.size(), image) || largeAllocations != 1) {
            std::fprintf(stderr, "PNG must allocate only the final C++ pixel representation\n");
            return 1;
        }
    }
    const auto beforePng = liveAllocations;
    caught = false;
    failLargeAllocation = true;
    try { mg::images::ImageInfo image; (void)mg::images::decodeImage(png.data(), png.size(), image); }
    catch (const std::bad_alloc&) { caught = true; }
    failLargeAllocation = false;
    return caught && liveAllocations == beforePng ? 0 : 1;
}
