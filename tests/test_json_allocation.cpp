#include <multigauge/json/Json.h>

#include <cstdlib>
#include <cstdio>
#include <new>

namespace {
bool failLargeAllocation = false;
int liveAllocations = 0;
}

void* operator new(std::size_t size) {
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

int main() {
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
    return mg::json::parse(input).valid() ? 0 : 1;
}
