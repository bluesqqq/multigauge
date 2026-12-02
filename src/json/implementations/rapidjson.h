#pragma once

#include <string>
#include <string_view>
#include <vector>
#include <cstdlib>
#include <new>

#include <rapidjson/document.h>

#include <multigauge/json/Document.h>

namespace mg::json::implementations::rapidjson {

// RapidJSON requires non-null allocation results. Borrow the base allocator
// so a failed pool constructor cannot leak an internally owned allocator.
struct CheckedAllocator {
    static constexpr bool kNeedFree = true;
    void* Malloc(std::size_t size) {
        if (!size) return nullptr;
        if (auto* p = std::malloc(size)) return p;
        throw std::bad_alloc{};
    }
    void* Realloc(void* p, std::size_t, std::size_t size) {
        if (!size) { std::free(p); return nullptr; }
        if (auto* next = std::realloc(p, size)) return next;
        throw std::bad_alloc{};
    }
    static void Free(void* p) noexcept { std::free(p); }
};
struct RapidAllocator : ::rapidjson::MemoryPoolAllocator<CheckedAllocator> {
    static CheckedAllocator& baseAllocator() { static CheckedAllocator base; return base; }
    RapidAllocator() : ::rapidjson::MemoryPoolAllocator<CheckedAllocator>(4 * 1024, &baseAllocator()) {}
};

using RapidDocument = ::rapidjson::GenericDocument<::rapidjson::UTF8<>, RapidAllocator, CheckedAllocator>;
using RapidValue = RapidDocument::ValueType;

struct DomWriter {
    struct Frame {
        RapidValue* value;
        bool object;
        std::string key;
    };

    RapidDocument& document;
    std::vector<Frame> frames;
    bool hasRoot = false;
    bool failed = false;

    bool append(RapidValue value, RapidValue** inserted = nullptr);
};

struct Storage {
    RapidAllocator allocator;
    RapidDocument document;
    std::string buffer;
    DomWriter writer{document};

    Storage() : allocator(), document(&allocator), buffer(), writer(document) {}
};

extern const ::mg::json::ReaderBackend readerBackend;
extern const ::mg::json::WriterBackend writerBackend;
extern const ::mg::json::DocumentBackend documentBackend;

bool writeNull(void* raw) noexcept;
bool writeBool(void* raw, bool v) noexcept;
bool writeInt64(void* raw, std::int64_t v) noexcept;
bool writeUint64(void* raw, std::uint64_t v) noexcept;
bool writeDouble(void* raw, double v) noexcept;
bool writeString(void* raw, std::string_view v) noexcept;
bool beginObject(void* raw) noexcept;
bool writeKey(void* raw, std::string_view key) noexcept;
bool endObject(void* raw) noexcept;
bool beginArray(void* raw) noexcept;
bool endArray(void* raw) noexcept;

void destroy(void* raw) noexcept;
Reader root(const void* raw) noexcept;
Writer writer(void* raw) noexcept;
std::string toString(const void* raw);

} // namespace mg::json::implementations::rapidjson
