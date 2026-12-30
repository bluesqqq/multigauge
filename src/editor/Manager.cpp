#include <multigauge/editor/Manager.h>

#include <cstdint>

#include <multigauge/editor/Clipboard.h>
#include <multigauge/editor/Editor.h>
#include <multigauge/io/Logger.h>
#include <multigauge/value/ValueRegistry.h>

namespace mg::editor {
namespace {
Editor* editor(Manager& manager, EditorId id) {
    return manager.find(id);
}

Result invalidEditor(io::Logger* logger, EditorId id) {
    constexpr const char* TAG = "EditorManager";

    if (logger) logger->log(io::LogLevel::Warn, TAG,
        "Invalid editor ID: slot=%u generation=%u",
        id.slot(),
        id.generation()
    );

    return Error("Invalid editor ID");
}

Result jsonResult(const std::string& json) {
    Result result = OkObject();
    json::Writer writer = result.data.writer();
    return writer.writeObject(
               [&](json::ObjectWriter& object) { return object.write("json", json); })
               ? std::move(result)
               : Error("Failed to build JSON result");
}

Result packageInfoResult(const Editor::PackageInfo& info) {
    Result result = OkObject();
    json::Writer writer = result.data.writer();
    return writer.writeObject([&](json::ObjectWriter& object) {
        return object.write("name", info.name) && object.write("author", info.author) &&
               object.write("description", info.description);
    })
               ? std::move(result)
               : Error("Failed to build package result");
}
} // namespace

namespace {
namespace detail {

Result setPackageInfo(
    Manager& manager, io::Logger* logger, EditorId id,
    const std::string& name,
    const std::string& author,
    const std::string& description
) {
    auto* value = editor(manager, id);
    if (!value) return invalidEditor(logger, id);
    const Editor::PackageInfo info{name, author, description};
    return value->setPackageInfo(info)
               ? packageInfoResult(value->packageInfo())
               : Error("Failed to set package info");
}

Result getPackageInfo(Manager& manager, io::Logger* logger, EditorId id) {
    auto* value = editor(manager, id);
    return value ? packageInfoResult(value->packageInfo()) : invalidEditor(logger, id);
}

Result getAssets(Manager& manager, io::Logger* logger, EditorId id) {
    auto* value = editor(manager, id);
    if (!value) return invalidEditor(logger, id);

    Result result = OkArray();
    json::Writer writer = result.data.writer();
    return writer.writeArray([&](json::ArrayWriter& output) {
        for (const auto& asset : value->assets()) {
            if (!output.writeObject([&](json::ObjectWriter& item) {
                    return item.write("name", asset.name) && item.write("mediaType", asset.mediaType) &&
                           item.write("data", asset.data);
                }))
                return false;
        }
        return true;
    }) ? std::move(result) : Error("Failed to build asset result");
}

Result setAsset(Manager& manager, io::Logger* logger, EditorId id, const std::string& name, const std::string& mediaType, const std::string& data) {
    auto* value = editor(manager, id);
    if (!value) return invalidEditor(logger, id);
    return value->setAsset({name, mediaType, data}) ? OkObject() : Error("Invalid package asset");
}

Result removeAsset(Manager& manager, io::Logger* logger, EditorId id, const std::string& name) {
    auto* value = editor(manager, id);
    if (!value) return invalidEditor(logger, id);
    return value->removeAsset(name) ? OkObject() : Error("Asset is unknown or still in use");
}

Result setFaceName(
    Manager& manager, io::Logger* logger, EditorId id,
    NodeId faceId,
    const std::string& name
) {
    auto* value = editor(manager, id);
    if (!value) return invalidEditor(logger, id);
    return value->setFaceName(faceId, name) ? OkObject() : Error("Invalid face ID");
}

Result getFaceName(
    Manager& manager, io::Logger* logger, EditorId id,
    NodeId faceId
) {
    auto* value = editor(manager, id);
    if (!value) return invalidEditor(logger, id);
    if (!value->getFace(faceId)) return Error("Invalid face ID");
    Result result = OkObject();
    json::Writer writer = result.data.writer();
    return writer.writeObject([&](json::ObjectWriter& object) {
        return object.write("id", static_cast<std::uint64_t>(faceId)) &&
               object.write("name", value->getFaceName(faceId));
    })
               ? std::move(result)
               : Error("Failed to build face result");
}

Result loadPackage(
    Manager& manager, io::Logger* logger, EditorId id,
    const std::string& text
) {
    auto* value = editor(manager, id);
    return !value ? invalidEditor(logger, id)
                  : (value->loadPackage(text) ? OkObject() : Error("Invalid package JSON"));
}

Result exportPackage(Manager& manager, io::Logger* logger, EditorId id) {
    auto* value = editor(manager, id);
    return value ? jsonResult(value->exportPackage()) : invalidEditor(logger, id);
}

Result getHierarchy(Manager& manager, io::Logger* logger, EditorId id) {
    auto* value = editor(manager, id);
    return value ? value->getHierarchy() : invalidEditor(logger, id);
}

Result listElementTypes(Manager& manager, io::Logger* logger, EditorId id) {
    auto* value = editor(manager, id);
    return value ? value->listElementTypes() : invalidEditor(logger, id);
}

Result listValueIDs(Manager& manager, io::Logger* logger, EditorId id, const ValueRegistry& values) {
    if (!editor(manager, id)) return invalidEditor(logger, id);

    Result result = OkArray();
    json::Writer writer = result.data.writer();
    return writer.writeArray([&](json::ArrayWriter& entries) {
        bool written = true;
        values.forEach([&](ValueHandle handle) {
            written = written && entries.write(values.id(handle));
        });
        return written;
    })
               ? std::move(result)
               : Error("Failed to list value IDs");
}

Result createFace(
    Manager& manager, io::Logger* logger, EditorId id,
    const std::string& text,
    FacePlacement where
) {
    auto* value = editor(manager, id);
    return value ? value->createFace(text, where) : invalidEditor(logger, id);
}

Result removeFace(
    Manager& manager, io::Logger* logger, EditorId id,
    NodeId faceId
) {
    auto* value = editor(manager, id);
    return value ? value->removeFace(faceId) : invalidEditor(logger, id);
}

Result reorderFace(
    Manager& manager, io::Logger* logger, EditorId id,
    NodeId faceId,
    std::size_t index
) {
    auto* value = editor(manager, id);
    return value ? value->reorderFace(faceId, index) : invalidEditor(logger, id);
}

Result createElement(
    Manager& manager, io::Logger* logger, EditorId id,
    const ElementPlacement& where,
    const std::string& text
) {
    auto* value = editor(manager, id);
    return value ? value->createElement(where, text) : invalidEditor(logger, id);
}

Result removeElement(
    Manager& manager, io::Logger* logger, EditorId id,
    ElementRef ref
) {
    auto* value = editor(manager, id);
    return value ? value->removeElement(ref) : invalidEditor(logger, id);
}

Result reorderElement(
    Manager& manager, io::Logger* logger, EditorId id,
    ElementRef ref,
    std::size_t index
) {
    auto* value = editor(manager, id);
    return value ? value->reorderElement(ref, index) : invalidEditor(logger, id);
}

Result moveElement(
    Manager& manager, io::Logger* logger, EditorId id,
    ElementRef ref,
    const ElementPlacement& where
) {
    auto* value = editor(manager, id);
    return value ? value->moveElement(ref, where) : invalidEditor(logger, id);
}

Result replaceElement(
    Manager& manager, io::Logger* logger, EditorId id,
    ElementRef ref,
    const std::string& text
) {
    auto* value = editor(manager, id);
    return value ? value->replaceElement(ref, text) : invalidEditor(logger, id);
}

Result setFaceProperty(
    Manager& manager, io::Logger* logger, EditorId id,
    NodeId faceId,
    const std::string& path,
    const std::string& text
) {
    auto* value = editor(manager, id);
    return value ? value->setFaceProperty(faceId, path, text) : invalidEditor(logger, id);
}

Result setFaceProperties(
    Manager& manager, io::Logger* logger, EditorId id, NodeId faceId,
    const std::vector<PropertyUpdate>& updates
) {
    auto* value = editor(manager, id);
    return value ? value->setFaceProperties(faceId, updates) : invalidEditor(logger, id);
}

Result mutateFaceCollection(
    Manager& manager, io::Logger* logger, EditorId id, NodeId faceId,
    const std::string& path, const std::string& text
) {
    auto* value = editor(manager, id);
    return value ? value->mutateFaceCollection(faceId, path, text) : invalidEditor(logger, id);
}

Result getFaceProperty(
    Manager& manager, io::Logger* logger, EditorId id,
    NodeId faceId,
    const std::string& path
) {
    auto* value = editor(manager, id);
    return value ? value->getFaceProperty(faceId, path) : invalidEditor(logger, id);
}

Result getFaceInspector(Manager& manager, io::Logger* logger, EditorId id, NodeId faceId) {
    auto* value = editor(manager, id);
    return value ? value->getFaceInspector(faceId) : invalidEditor(logger, id);
}

Result getFacePropertyInspector(Manager& manager, io::Logger* logger, EditorId id, NodeId faceId, const std::string& path) {
    auto* value = editor(manager, id);
    return value ? value->getFacePropertyInspector(faceId, path) : invalidEditor(logger, id);
}

Result getFaceCollectionItemInspector(
    Manager& manager, io::Logger* logger, EditorId id, NodeId faceId, const std::string& path, std::size_t index
) {
    auto* value = editor(manager, id);
    return value ? value->getFaceCollectionItemInspector(faceId, path, index) : invalidEditor(logger, id);
}

Result setElementProperty(
    Manager& manager, io::Logger* logger, EditorId id,
    ElementRef ref,
    const std::string& path,
    const std::string& text
) {
    auto* value = editor(manager, id);
    return value ? value->setElementProperty(ref, path, text) : invalidEditor(logger, id);
}

Result setElementProperties(
    Manager& manager, io::Logger* logger, EditorId id, ElementRef ref,
    const std::vector<PropertyUpdate>& updates
) {
    auto* value = editor(manager, id);
    return value ? value->setElementProperties(ref, updates) : invalidEditor(logger, id);
}

Result mutateElementCollection(
    Manager& manager, io::Logger* logger, EditorId id, ElementRef ref,
    const std::string& path, const std::string& text
) {
    auto* value = editor(manager, id);
    return value ? value->mutateElementCollection(ref, path, text) : invalidEditor(logger, id);
}

Result getElementProperty(
    Manager& manager, io::Logger* logger, EditorId id,
    ElementRef ref,
    const std::string& path
) {
    auto* value = editor(manager, id);
    return value ? value->getElementProperty(ref, path) : invalidEditor(logger, id);
}

Result getElementInspector(Manager& manager, io::Logger* logger, EditorId id, ElementRef ref) {
    auto* value = editor(manager, id);
    return value ? value->getElementInspector(ref) : invalidEditor(logger, id);
}

Result getElementPropertyInspector(Manager& manager, io::Logger* logger, EditorId id, ElementRef ref, const std::string& path) {
    auto* value = editor(manager, id);
    return value ? value->getElementPropertyInspector(ref, path) : invalidEditor(logger, id);
}

Result getElementCollectionItemInspector(
    Manager& manager, io::Logger* logger, EditorId id, ElementRef ref, const std::string& path, std::size_t index
) {
    auto* value = editor(manager, id);
    return value ? value->getElementCollectionItemInspector(ref, path, index) : invalidEditor(logger, id);
}

ClipboardState::Kind clipboardKind(const Manager& manager) {
    return manager.clipboard().kind;
}

void clearClipboard(Manager& manager) {
    manager.clipboard().clear();
}

Result copyFace(
    Manager& manager, io::Logger* logger, EditorId id,
    NodeId faceId
) {
    auto* value = editor(manager, id);
    if (!value) return invalidEditor(logger, id);
    Result result = value->serializeFace(faceId);
    if (!result.ok) return result;
    std::string_view text;
    if (!result.data.root().member("json").read(text)) return Error("Invalid serialized face");
    manager.clipboard() = {ClipboardState::Kind::Face, std::string(text)};
    return OkObject();
}

Result cutFace(
    Manager& manager, io::Logger* logger, EditorId id,
    NodeId faceId
) {
    Result result = copyFace(manager, logger, id, faceId);
    if (!result.ok) return std::move(result);
    return removeFace(manager, logger, id, faceId);
}

Result pasteFace(
    Manager& manager, io::Logger* logger, EditorId id,
    FacePlacement where
) {
    auto* value = editor(manager, id);
    if (!value) return invalidEditor(logger, id);
    return manager.clipboard().kind == ClipboardState::Kind::Face
               ? value->createFace(manager.clipboard().json, where)
               : Error("Clipboard does not contain a face");
}

Result copyElement(
    Manager& manager, io::Logger* logger, EditorId id,
    ElementRef ref
) {
    auto* value = editor(manager, id);
    if (!value) return invalidEditor(logger, id);
    Result result = value->serializeElement(ref);
    if (!result.ok) return result;
    std::string_view text;
    if (!result.data.root().member("json").read(text)) return Error("Invalid serialized element");
    manager.clipboard() = {ClipboardState::Kind::Element, std::string(text)};
    return OkObject();
}

Result cutElement(
    Manager& manager, io::Logger* logger, EditorId id,
    ElementRef ref
) {
    Result result = copyElement(manager, logger, id, ref);
    if (!result.ok) return std::move(result);
    return removeElement(manager, logger, id, ref);
}

Result pasteElement(
    Manager& manager, io::Logger* logger, EditorId id,
    const ElementPlacement& where
) {
    auto* value = editor(manager, id);
    if (!value) return invalidEditor(logger, id);
    return manager.clipboard().kind == ClipboardState::Kind::Element
               ? value->createElement(where, manager.clipboard().json)
               : Error("Clipboard does not contain an element");
}

Result pasteToReplaceElement(
    Manager& manager, io::Logger* logger, EditorId id,
    ElementRef ref
) {
    auto* value = editor(manager, id);
    if (!value) return invalidEditor(logger, id);
    return manager.clipboard().kind == ClipboardState::Kind::Element
               ? value->replaceElement(ref, manager.clipboard().json)
               : Error("Clipboard does not contain an element");
}

Result getHistory(Manager& manager, io::Logger* logger, EditorId id) {
    auto* value = editor(manager, id);
    return value ? value->getHistory() : invalidEditor(logger, id);
}

} // namespace detail
} // namespace

} // namespace mg::editor

namespace mg::editor {

Result Manager::setPackageInfo(EditorId id, const std::string& name, const std::string& author, const std::string& description) { return detail::setPackageInfo(*this, logger_, id, name, author, description); }
Result Manager::getPackageInfo(EditorId id) { return detail::getPackageInfo(*this, logger_, id); }
Result Manager::getAssets(EditorId id) { return detail::getAssets(*this, logger_, id); }
Result Manager::setAsset(EditorId id, const std::string& name, const std::string& mediaType, const std::string& data) { return detail::setAsset(*this, logger_, id, name, mediaType, data); }
Result Manager::removeAsset(EditorId id, const std::string& name) { return detail::removeAsset(*this, logger_, id, name); }
Result Manager::setFaceName(EditorId id, NodeId faceId, const std::string& name) { return detail::setFaceName(*this, logger_, id, faceId, name); }
Result Manager::getFaceName(EditorId id, NodeId faceId) { return detail::getFaceName(*this, logger_, id, faceId); }
Result Manager::loadPackage(EditorId id, const std::string& json) { return detail::loadPackage(*this, logger_, id, json); }
Result Manager::exportPackage(EditorId id) { return detail::exportPackage(*this, logger_, id); }
Result Manager::getHierarchy(EditorId id) { return detail::getHierarchy(*this, logger_, id); }
Result Manager::listElementTypes(EditorId id) { return detail::listElementTypes(*this, logger_, id); }
Result Manager::listValueIDs(EditorId id) { return detail::listValueIDs(*this, logger_, id, values_); }
Result Manager::createFace(EditorId id, const std::string& json, FacePlacement where) { return detail::createFace(*this, logger_, id, json, where); }
Result Manager::removeFace(EditorId id, NodeId faceId) { return detail::removeFace(*this, logger_, id, faceId); }
Result Manager::reorderFace(EditorId id, NodeId faceId, std::size_t index) { return detail::reorderFace(*this, logger_, id, faceId, index); }
Result Manager::createElement(EditorId id, const ElementPlacement& where, const std::string& json) { return detail::createElement(*this, logger_, id, where, json); }
Result Manager::removeElement(EditorId id, ElementRef element) { return detail::removeElement(*this, logger_, id, element); }
Result Manager::reorderElement(EditorId id, ElementRef element, std::size_t index) { return detail::reorderElement(*this, logger_, id, element, index); }
Result Manager::moveElement(EditorId id, ElementRef element, const ElementPlacement& where) { return detail::moveElement(*this, logger_, id, element, where); }
Result Manager::replaceElement(EditorId id, ElementRef element, const std::string& json) { return detail::replaceElement(*this, logger_, id, element, json); }
Result Manager::setFaceProperty(EditorId id, NodeId faceId, const std::string& path, const std::string& json) { return detail::setFaceProperty(*this, logger_, id, faceId, path, json); }
Result Manager::setFaceProperties(EditorId id, NodeId faceId, const std::vector<PropertyUpdate>& updates) { return detail::setFaceProperties(*this, logger_, id, faceId, updates); }
Result Manager::mutateFaceCollection(EditorId id, NodeId faceId, const std::string& path, const std::string& json) { return detail::mutateFaceCollection(*this, logger_, id, faceId, path, json); }
Result Manager::getFaceProperty(EditorId id, NodeId faceId, const std::string& path) { return detail::getFaceProperty(*this, logger_, id, faceId, path); }
Result Manager::getFaceInspector(EditorId id, NodeId faceId) { return detail::getFaceInspector(*this, logger_, id, faceId); }
Result Manager::getFacePropertyInspector(EditorId id, NodeId faceId, const std::string& path) { return detail::getFacePropertyInspector(*this, logger_, id, faceId, path); }
Result Manager::getFaceCollectionItemInspector(EditorId id, NodeId faceId, const std::string& path, std::size_t index) { return detail::getFaceCollectionItemInspector(*this, logger_, id, faceId, path, index); }
Result Manager::setElementProperty(EditorId id, ElementRef element, const std::string& path, const std::string& json) { return detail::setElementProperty(*this, logger_, id, element, path, json); }
Result Manager::setElementProperties(EditorId id, ElementRef element, const std::vector<PropertyUpdate>& updates) { return detail::setElementProperties(*this, logger_, id, element, updates); }
Result Manager::mutateElementCollection(EditorId id, ElementRef element, const std::string& path, const std::string& json) { return detail::mutateElementCollection(*this, logger_, id, element, path, json); }
Result Manager::getElementProperty(EditorId id, ElementRef element, const std::string& path) { return detail::getElementProperty(*this, logger_, id, element, path); }
Result Manager::getElementInspector(EditorId id, ElementRef element) { return detail::getElementInspector(*this, logger_, id, element); }
Result Manager::getElementPropertyInspector(EditorId id, ElementRef element, const std::string& path) { return detail::getElementPropertyInspector(*this, logger_, id, element, path); }
Result Manager::getElementCollectionItemInspector(EditorId id, ElementRef element, const std::string& path, std::size_t index) { return detail::getElementCollectionItemInspector(*this, logger_, id, element, path, index); }
ClipboardState::Kind Manager::clipboardKind() const { return detail::clipboardKind(*this); }
void Manager::clearClipboard() { detail::clearClipboard(*this); }
Result Manager::copyFace(EditorId id, NodeId faceId) { return detail::copyFace(*this, logger_, id, faceId); }
Result Manager::cutFace(EditorId id, NodeId faceId) { return detail::cutFace(*this, logger_, id, faceId); }
Result Manager::pasteFace(EditorId id, FacePlacement where) { return detail::pasteFace(*this, logger_, id, where); }
Result Manager::copyElement(EditorId id, ElementRef element) { return detail::copyElement(*this, logger_, id, element); }
Result Manager::cutElement(EditorId id, ElementRef element) { return detail::cutElement(*this, logger_, id, element); }
Result Manager::pasteElement(EditorId id, const ElementPlacement& where) { return detail::pasteElement(*this, logger_, id, where); }
Result Manager::pasteToReplaceElement(EditorId id, ElementRef element) { return detail::pasteToReplaceElement(*this, logger_, id, element); }
Result Manager::getHistory(EditorId id) { return detail::getHistory(*this, logger_, id); }

} // namespace mg::editor
