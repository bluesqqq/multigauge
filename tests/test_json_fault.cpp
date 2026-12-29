#include <multigauge/json/Json.h>
#include <cstdlib>
#include <new>
#include <cstdio>
#include <multigauge/package/Manager.h>
#include <multigauge/gauge/elements/Graph.h>
#include "MemoryFileSystem.h"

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
int main() {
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

    // Package allocations may fail after disk mutation. Rebuild must preserve
    // the survivor and never expose an uncommitted candidate.
    cFailure = false;
    const std::string package = R"({"name":"Survivor","author":"A","description":"","faces":[{"name":"F","face":{}}]})";
    for (int point = 0; point < 180; ++point) {
        mg::test::MemoryFileSystem fs;
        mg::package::Manager manager(fs, "/data");
        if (!manager.importPackage(package).ok) return 4;
        remaining = point;
        try { (void)manager.importPackage(package); } catch (const std::bad_alloc&) {}
        remaining = -1;
        if (!manager.rebuildLibrary()) return 5;
        if (!manager.exportPackage("survivor").ok) return 5;
    }
    mg::gauge::Graph graph;
    remaining = 0;
    graph.update(std::chrono::milliseconds(1)); // first storage allocation fails locally
    remaining = -1;
    if (graph.sampleCount() != 0) return 6;
    for (int i = 0; i < 8; ++i) graph.update(std::chrono::milliseconds(1));
    remaining = 0;
    graph.update(std::chrono::milliseconds(1)); // growth failure compacts existing history
    remaining = -1;
    if (graph.sampleCount() > 8 || graph.sampleCount() < 2) return 7;

    const std::string oversized = "{\"name\":\"Large\",\"author\":\"A\",\"description\":\"\",\"faces\":[{\"name\":\"F\",\"face\":{\"children\":[{\"type\":\"text\",\"text\":\"" + std::string(270*1024,'x') + "\"}]}}]}";
    auto oversizedDoc = mg::json::parse(oversized);
    mg::test::MemoryFileSystem boundedFs;
    mg::package::Manager bounded(boundedFs,"/data");
    failLargePayload = true;
    auto rejected = bounded.importPackage(oversizedDoc.root());
    failLargePayload = false;
    if (rejected.ok || rejected.error != "Face exceeds installed document byte limit" || !boundedFs.files.empty()) return 8;
    if (!bounded.importPackage(package).ok) return 9;
    return 0;
}
