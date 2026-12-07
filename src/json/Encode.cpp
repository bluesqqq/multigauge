#include <multigauge/json/Encode.h>
#include "implementations/rapidjson.h"
#include <rapidjson/writer.h>

namespace mg::json {
namespace {
struct Sink {
    using Ch = char;
    std::size_t size = 0, limit;
    bool exceeded = false;
    std::string* output = nullptr;
    void Put(char value) {
        if (size == limit) { exceeded = true; return; }
        ++size;
        if (output) output->push_back(value);
    }
    void Flush() {}
};
using Encoder = ::rapidjson::Writer<Sink, ::rapidjson::UTF8<>, ::rapidjson::UTF8<>, implementations::rapidjson::CheckedAllocator>;
struct State { Encoder& writer; Sink& sink; std::size_t depth, maxDepth; EncodeStatus status = EncodeStatus::Ok; };
bool visit(State& state, Reader value);
bool member(void* raw, std::string_view key, Reader value) {
    auto& state = *static_cast<State*>(raw);
    return state.writer.Key(key.data(), static_cast<::rapidjson::SizeType>(key.size())) && visit(state,value);
}
bool visit(State& state, Reader value) {
    if (state.sink.exceeded) return false;
    auto& writer = state.writer;
    switch (value.type()) {
    case Type::Null: return writer.Null();
    case Type::Bool: { bool v; return value.read(v) && writer.Bool(v); }
    case Type::Int: { std::int64_t v; return value.read(v) && writer.Int64(v); }
    case Type::Uint: { std::uint64_t v; return value.read(v) && writer.Uint64(v); }
    case Type::Number: { double v; return value.read(v) && writer.Double(v); }
    case Type::String: { std::string_view v; return value.read(v) && writer.String(v.data(),static_cast<::rapidjson::SizeType>(v.size())); }
    case Type::Array:
    case Type::Object: {
        if (state.depth == state.maxDepth) { state.status = EncodeStatus::TooDeep; return false; }
        ++state.depth;
        const bool object = value.isObject();
        bool ok = object ? writer.StartObject() : writer.StartArray();
        if (object) ok = ok && value.forEachMember(member, &state);
        else for (std::size_t i = 0; ok && i < value.size(); ++i) ok = visit(state,value.element(i));
        --state.depth;
        return ok && (object ? writer.EndObject() : writer.EndArray());
    }
    default: return false;
    }
}
EncodeStatus run(Reader value, Sink& sink, std::size_t maxDepth) {
    Encoder writer(sink);
    State state{writer,sink,0,maxDepth};
    const bool ok = visit(state,value);
    if (sink.exceeded) return EncodeStatus::TooLarge;
    if (state.status != EncodeStatus::Ok) return state.status;
    return ok ? EncodeStatus::Ok : EncodeStatus::Invalid;
}
}
EncodeStatus measure(Reader value, std::size_t& bytes, std::size_t maxBytes, std::size_t maxDepth) {
    Sink sink{0,maxBytes};
    const auto status = run(value,sink,maxDepth);
    bytes = sink.size;
    return status;
}
EncodeStatus encode(Reader value, std::string& out, std::size_t maxBytes, std::size_t maxDepth) {
    std::size_t bytes = 0;
    const auto status = measure(value,bytes,maxBytes,maxDepth);
    if (status != EncodeStatus::Ok) return status;
    std::string result;
    result.reserve(bytes);
    Sink sink{0,bytes,false,&result};
    const auto written = run(value,sink,maxDepth);
    if (written == EncodeStatus::Ok) out = std::move(result);
    return written;
}
}
