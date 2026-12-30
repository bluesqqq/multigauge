#include <multigauge/properties/PropertyObject.h>

#include <cstring>

namespace mg {
namespace {
struct LoadContext {
    PropertyObject* object;
    const ValueRegistry* values;
};
bool loadMember(void* context, std::string_view key, json::Reader value) {
    auto& load = *static_cast<LoadContext*>(context);
    auto* object = load.object;
    const Property* property = object->findProperty(key);
    return !property || !property->set || property->set(object, value, load.values);
}
}

const Property* PropertyObject::findProperty(std::string_view key) const {
    if (key.empty()) return nullptr;
    const Property* found = nullptr;
    propertyList().forEach(this, [&](const Property& prop) {
        if (!found && prop.key && key == prop.key) found = &prop;
    });
    return found;
}

bool PropertyObject::setProperty(std::string_view key, json::Reader value, const ValueRegistry* values) {
    const Property* property = findProperty(key);
    return property && property->set && property->set(this, value, values);
}

bool PropertyObject::getProperty(std::string_view key, json::Writer& writer, const ValueRegistry* values) const {
    const Property* property = findProperty(key);
    return property && property->get && property->get(this, writer, values);
}

bool PropertyObject::loadProperties(json::Reader object, const ValueRegistry* values) {
    LoadContext load{this, values};
    return object.isObject() && object.forEachMember(&loadMember, &load);
}

bool PropertyObject::saveProperties(json::Writer& writer, const ValueRegistry* values) const {
    return writer.writeObject([&](json::ObjectWriter& object) { return savePropertyMembers(object, values); });
}

bool PropertyObject::savePropertyMembers(json::ObjectWriter& object, const ValueRegistry* values) const {
    if (const char* type = typeId(); type && !object.write(TYPE_KEY, type)) return false;
    bool success = true;
    propertyList().forEach(this, [&](const Property& property) {
        if (!success || !property.key || !property.get || findProperty(property.key) != &property) return;
        success = object.writeValue(property.key, [&](json::Writer& value) { return property.get(this, value, values); });
    });
    return success;
}

bool PropertyObject::writePropertiesMeta(json::Writer& writer, const ValueRegistry* values) const {
#if !MG_BUILD_EDITOR
    return writer.writeArray([](json::ArrayWriter&) { return true; });
#else
    return writer.writeArray([&](json::ArrayWriter& array) { return writePropertiesMeta(array, values); });
#endif
}

bool PropertyObject::writePropertiesMeta(json::ArrayWriter& writer, const ValueRegistry* values) const {
#if !MG_BUILD_EDITOR
    (void)writer;
    return true;
#else
    bool success = true;
    propertyList().forEach(this, [&](const Property& property) {
        if (!success || !property.key || findProperty(property.key) != &property) return;
        success = writePropertyMeta(writer.writer(), property, values);
    });
    return success;
#endif
}

bool PropertyObject::writePropertyMeta(json::Writer& writer, const Property& prop, const ValueRegistry* values) const {
#if !MG_BUILD_EDITOR
    (void)prop;
    return writer.writeObject([](json::ObjectWriter&) { return true; });
#else
    return writer.writeObject([&](json::ObjectWriter& object) {
        if (!object.write("key", prop.key ? prop.key : "") ||
            !object.write("nullable", prop.meta.nullable) ||
            (prop.meta.getOptions && !object.writeValue("options", prop.meta.getOptions)) ||
            (prop.meta.getDefault && !object.writeValue("default", prop.meta.getDefault))) return false;
        if (prop.getChild) {
            if (prop.meta.getTypes && !object.writeObject("types", [&](json::ObjectWriter& types) {
                const PropertyObject* child = prop.getChild(this);
                if (child && child->typeId()) { if (!types.write("current", child->typeId())) return false; }
                else if (!types.writeValue("current", [](json::Writer& value) { return value.null(); })) return false;
                return types.writeValue("all", prop.meta.getTypes);
            })) return false;
            const PropertyObject* child = prop.getChild(this);
            if (!object.writeArray("properties", [&](json::ArrayWriter& properties) {
                if (!child) return true;
                return child->writePropertiesMeta(properties, values);
            })) return false;
            return !child || !child->hasInspectorLayout() ||
                   object.writeValue("layout", [&](json::Writer& layout) {
                       return child->writeInspectorLayout(layout);
                   });
        }
        if (!object.writeValue("value", [&](json::Writer& value) { return prop.get ? prop.get(this, value, values) : value.null(); })) return false;
        const CollectionMetadata* collectionMeta = prop.meta.collection;
        if (!collectionMeta || !collectionMeta->getItems) return true;
        return object.writeObject("collection", [&](json::ObjectWriter& collection) {
            return (!prop.meta.getTypes || collection.writeValue("types", prop.meta.getTypes)) &&
                   (!collectionMeta->getDefault || collection.writeValue("default", [&](json::Writer& value) {
                       return collectionMeta->getDefault(this, value, values);
                   })) &&
                   (!collectionMeta->mutate || collection.writeArray("operations", [](json::ArrayWriter& operations) {
                       return operations.write("append") && operations.write("remove") && operations.write("update") &&
                              operations.write("mutate");
                   })) &&
                   collection.writeValue("items", [&](json::Writer& items) {
                       return collectionMeta->getItems(this, items, values);
                   });
        });
    });
#endif
}

#if MG_BUILD_EDITOR
bool PropertyObject::writeInspectorLayout(json::Writer&) const {
    return false;
}

bool PropertyObject::writeInspectorMeta(json::Writer& writer, const ValueRegistry* values) const {
    return writer.writeObject([&](json::ObjectWriter& object) {
        if (!object.writeValue("properties", [&](json::Writer& properties) {
                return writePropertiesMeta(properties, values);
            })) return false;
        return !hasInspectorLayout() || object.writeValue("layout", [&](json::Writer& layout) {
            return writeInspectorLayout(layout);
        });
    });
}
#endif

std::vector<std::string> PropertyObject::splitPath(const std::string& path) {
    std::vector<std::string> parts; std::string current;
    for (char c : path) { if (c == '.') { if (!current.empty()) { parts.push_back(std::move(current)); current.clear(); } } else current.push_back(c); }
    if (!current.empty()) parts.push_back(std::move(current));
    return parts;
}

bool PropertyObject::resolvePath(const std::string& path, PropertyObject*& owner, const Property*& prop) {
    owner = nullptr; prop = nullptr; const auto parts = splitPath(path); if (parts.empty()) return false; PropertyObject* current = this;
    for (std::size_t i = 0; i < parts.size(); ++i) { const Property* found = current->findProperty(parts[i].c_str()); if (!found) return false; if (i + 1 == parts.size()) { owner = current; prop = found; return true; } const PropertyObject* child = found->getChild ? found->getChild(current) : nullptr; if (!child) return false; current = const_cast<PropertyObject*>(child); }
    return false;
}

bool PropertyObject::resolvePath(const std::string& path, const PropertyObject*& owner, const Property*& prop) const {
    owner = nullptr; prop = nullptr; const auto parts = splitPath(path); if (parts.empty()) return false; const PropertyObject* current = this;
    for (std::size_t i = 0; i < parts.size(); ++i) { const Property* found = current->findProperty(parts[i].c_str()); if (!found) return false; if (i + 1 == parts.size()) { owner = current; prop = found; return true; } if (!found->getChild || !(current = found->getChild(current))) return false; }
    return false;
}

} // namespace mg
