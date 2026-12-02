#include <multigauge/json/Document.h>
#include "implementations/rapidjson.h"
#include <memory>

namespace mg::json {

Document parse(std::string_view text) {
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
