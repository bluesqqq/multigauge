#include <multigauge/json/Document.h>
#include "implementations/rapidjson.h"
#include <memory>
#include <multigauge/ResourcePolicy.h>

namespace mg::json {

Document parse(std::string_view text) { return parse(text, ResourcePolicy{}.maxJsonDepth); }

Document parse(std::string_view text, std::size_t maxDepth) {
    std::size_t depth = 0;
    bool quoted = false, escaped = false;
    for (char ch : text) {
        if (quoted) {
            if (escaped) escaped = false;
            else if (ch == '\\') escaped = true;
            else if (ch == '"') quoted = false;
        } else if (ch == '"') quoted = true;
        else if (ch == '{' || ch == '[') { if (++depth > maxDepth) return {}; }
        else if ((ch == '}' || ch == ']') && depth) --depth;
    }
    auto storage = std::make_unique<implementations::rapidjson::Storage>();
    if (text.size() >= storage->buffer.max_size()) return {};
    storage->buffer.reserve(text.size() + 1);
    storage->buffer.assign(text);
    storage->buffer.push_back('\0');
    storage->document.ParseInsitu(storage->buffer.data());
    if (storage->document.HasParseError()) {
        return {};
    }
    return Document::adopt(implementations::rapidjson::documentBackend, storage.release());
}

Document object() {
    auto* storage = new implementations::rapidjson::Storage;
    storage->document.SetObject();
    storage->writer.hasRoot = true;
    return Document::adopt(implementations::rapidjson::documentBackend, storage);
}

Document array() {
    auto* storage = new implementations::rapidjson::Storage;
    storage->document.SetArray();
    storage->writer.hasRoot = true;
    return Document::adopt(implementations::rapidjson::documentBackend, storage);
}

} // namespace mg::json
