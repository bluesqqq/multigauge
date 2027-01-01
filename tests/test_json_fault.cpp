#include <multigauge/json/Json.h>
#include <cstdlib>
#include <new>
#include <cstdio>
#include <multigauge/package/Manager.h>
#include <multigauge/gauge/elements/Graph.h>
#include "MemoryFileSystem.h"
#include "ProviderLifetimeFixture.h"
#include "RuntimeFaultFixture.h"

namespace { int remaining = -1; bool cFailure = false; bool failLargePayload = false; }
void* operator new(std::size_t n) {
    if (failLargePayload && n >= 4096) throw std::bad_alloc{};
    if (!cFailure && remaining >= 0 && remaining-- == 0) throw std::bad_alloc{};
    if (auto* p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc{};
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete[](void* p) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t) noexcept { ::operator delete(p); }
#ifdef MG_WRAP_C_ALLOCATIONS
extern "C" void* __real_malloc(std::size_t);
extern "C" void* __real_realloc(void*, std::size_t);
extern "C" void* __wrap_malloc(std::size_t n) {
    if (failLargePayload && n >= 4096) return nullptr;
    if (cFailure && remaining >= 0 && remaining-- == 0) return nullptr;
    return __real_malloc(n);
}
extern "C" void* __wrap_realloc(void* p, std::size_t n) {
    if (failLargePayload && n >= 4096) return nullptr;
    if (cFailure && remaining >= 0 && remaining-- == 0) return nullptr;
    return __real_realloc(p, n);
}
#endif
#ifdef MG_WRAP_C_ALLOCATIONS
namespace {

// The default provider configuration owns a RapidJSON allocator, whose C
// allocations are exercised here in addition to the C++ allocation sweep.
bool providerConfigurationAllocationFailures() {
    mg::ValueRegistry valueRegistry;
    unsigned failures = 0;
    for (int point = 0; point < 32; ++point) {
        mg::test::MemoryFileSystem fs;
        mg::test::ProviderProbe existingProbe, candidateProbe;
        mg::sensor::Manager manager(fs, "/data", valueRegistry);
        if (!manager.load()) return false;
        auto existing = std::make_unique<mg::test::ObservedProvider>(manager, existingProbe, "existing", "rpm");
        const auto* existingView = existing.get();
        if (!manager.registerProvider(std::move(existing))) return false;
        auto candidate = std::make_unique<mg::test::ObservedProvider>(
            manager, candidateProbe, "candidate-provider-identifier", "speed");
        candidate->allocateOnLoad = true;

        bool registered = false;
        cFailure = true;
        remaining = point;
        try {
            registered = manager.registerProvider(std::move(candidate));
        } catch (const std::bad_alloc&) {}
        remaining = -1;
        cFailure = false;

        if (registered) return failures > 0;
        ++failures;
        if (candidateProbe.destructions != 1 || !candidateProbe.unindexedBeforeDestruction ||
            manager.findProvider("candidate-provider-identifier") ||
            manager.providerConfiguration("candidate-provider-identifier").ok ||
            manager.findProvider("existing") != existingView ||
            manager.findSensor("existing", "rpm") != existingView->sensorAt(0)) return false;
        if (!manager.registerProvider(std::make_unique<mg::test::ObservedProvider>(
            manager, candidateProbe, "candidate-provider-identifier", "speed"))) return false;
    }
    return false;
}

bool runtimeJsonAllocationFailures() {
    unsigned rejected = 0;
    for (int point = 0; point < 512; ++point) {
        mg::test::MemoryFileSystem fs;
        if (!mg::test::seedRuntimeDocuments(fs)) return false;
        mg::test::RuntimeFaultClock clock;
        mg::Runtime runtime(fs, clock, {.dataRoot = mg::test::RuntimeFaultRoot});
        cFailure = true;
        remaining = point;
        const bool initialized = runtime.init();
        const bool injected = remaining < 0;
        remaining = -1;
        cFailure = false;
        if (runtime.initialized() != initialized) return false;
        if (!initialized) {
            ++rejected;
            if (!runtime.init()) return false;
        }
        if (!runtime.values().resolve("durable").valid() || runtime.contexts().count() != 0) return false;
        runtime.shutdown();
        if (!injected) {
            std::printf("Runtime JSON allocator failure checkpoints: %d; rejected=%u\n", point, rejected);
            return rejected > 0;
        }
    }
    return false;
}

} // namespace
#endif

int main() {
#ifdef MG_WRAP_C_ALLOCATIONS
    if (!runtimeJsonAllocationFailures()) {
        std::fprintf(stderr, "Runtime JSON allocation failure could not retry\n");
        return 10;
    }
#endif
    mg::ValueRegistry valueRegistry;
    const std::string input = "{\"long property name\":[" + std::string(200, ' ') +
        "{\"text\":\"" + std::string(12000, 'x') + "\"},1,2,3]}";
    for (int mode = 0; mode < 2; ++mode) {
#ifndef MG_WRAP_C_ALLOCATIONS
        if (mode) continue;
#endif
        cFailure = mode != 0;
        for (int point = 0; point < 80; ++point) {
            remaining = point;
            try { auto doc = mg::json::parse(input); if (doc.valid()) (void)doc.toString(); }
            catch (const std::bad_alloc&) {}
            remaining = -1;
            auto source = mg::json::parse(input);
            auto target = mg::json::object();
            auto writer = target.writer();
            remaining = point;
            bool copied = writer.write(source.root());
            remaining = -1;
            if (!copied && writer.write(42)) return 1; // failure poisons this writer
            if (copied && target.toString() != source.toString()) return 2;
            if (!mg::json::parse(input).valid()) return 3;
        }
    }

#ifdef MG_WRAP_C_ALLOCATIONS
    if (!providerConfigurationAllocationFailures()) return 10;
#endif

    // Package allocations may fail after disk mutation. Rebuild must preserve
    // the survivor and never expose an uncommitted candidate.
    cFailure = false;
    const std::string package = R"({"name":"Survivor","author":"A","description":"","faces":[{"name":"F","face":{}}]})";
    for (int point = 0; point < 180; ++point) {
        mg::test::MemoryFileSystem fs;
        mg::package::Manager manager(fs, "/data", valueRegistry);
        if (!manager.importPackage(package).ok) return 4;
        remaining = point;
        try { (void)manager.importPackage(package); } catch (const std::bad_alloc&) {}
        remaining = -1;
        if (!manager.rebuildLibrary()) return 5;
        if (!manager.exportPackage("survivor").ok) return 5;
    }
    mg::gauge::Graph graph;
    remaining = 0;
    graph.update(std::chrono::milliseconds(1), valueRegistry); // first storage allocation fails locally
    remaining = -1;
    if (graph.sampleCount() != 0) return 6;
    for (int i = 0; i < 8; ++i) graph.update(std::chrono::milliseconds(1), valueRegistry);
    remaining = 0;
    graph.update(std::chrono::milliseconds(1), valueRegistry); // growth failure compacts existing history
    remaining = -1;
    if (graph.sampleCount() > 8 || graph.sampleCount() < 2) return 7;

    const std::string oversized = "{\"name\":\"Large\",\"author\":\"A\",\"description\":\"\",\"faces\":[{\"name\":\"F\",\"face\":{\"children\":[{\"type\":\"text\",\"text\":\"" + std::string(270*1024,'x') + "\"}]}}]}";
    auto oversizedDoc = mg::json::parse(oversized);
    mg::test::MemoryFileSystem boundedFs;
    mg::package::Manager bounded(boundedFs,"/data", valueRegistry);
    failLargePayload = true;
    auto rejected = bounded.importPackage(oversizedDoc.root());
    failLargePayload = false;
    if (rejected.ok || rejected.error != "Face exceeds installed document byte limit" || !boundedFs.files.empty()) return 8;
    if (!bounded.importPackage(package).ok) return 9;
    return 0;
}
