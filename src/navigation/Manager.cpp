#include <multigauge/navigation/Manager.h>

#if MG_BUILD_EDITOR
#include <multigauge/editor/Manager.h>
#include <multigauge/screens/EditorScreen.h>
#endif
#include <multigauge/gauge/GaugeFace.h>
#include <multigauge/package/Manager.h>
#include <multigauge/screens/GaugeScreen.h>
#include <multigauge/screens/Screen.h>
#include <multigauge/utils/Json.h>

#include <memory>

namespace mg::navigation {

Manager::Manager(
    context::Manager& contexts,
    package::Manager& packages,
    const ValueRegistry& values
#if MG_BUILD_EDITOR
    , editor::Manager& editors
#endif
) : contexts_(contexts),
    packages_(packages), values_(values)
#if MG_BUILD_EDITOR
    , editors_(editors)
#endif
{}

namespace {

bool loadFace(json::Reader value, std::unique_ptr<gauge::GaugeFace>& face, const ResourcePolicy& policy, const ValueRegistry& values) {
    if (!value.isObject()) return false;

    auto next = std::make_unique<gauge::GaugeFace>(policy);
    if (!next->load(value, &values)) return false;

    face = std::move(next);
    return true;
}

} // namespace

bool Manager::showGauge(ContextId id, const std::string& json) {
    try {
    auto document = json::parse(json, packages_.resourcePolicy().maxJsonDepth);
    std::unique_ptr<gauge::GaugeFace> face;
    if (!document.valid() || !loadFace(document.root(), face, packages_.resourcePolicy(), values_)) return false;

    auto screen = std::make_unique<GaugeScreen>();
    screen->setFace(std::move(face));
    return contexts_.setScreen(id, std::move(screen));
    } catch (const std::bad_alloc&) { return false; }
}

bool Manager::showGauge(ContextId id, std::string_view packageId, std::string_view faceId) {
    try {
    const std::string packageIdCopy(packageId);
    const std::string faceIdCopy(faceId);
    Result result = packages_.getFace(packageIdCopy, faceIdCopy);
    std::unique_ptr<gauge::GaugeFace> face;
    if (!result.ok || !loadFace(result.data.root(), face, packages_.resourcePolicy(), values_)) return false;

    auto screen = std::make_unique<GaugeScreen>();
    screen->setFace(std::move(face), packageIdCopy, faceIdCopy);
    return contexts_.setScreen(id, std::move(screen));
    } catch (const std::bad_alloc&) { return false; }
}

#if MG_BUILD_EDITOR
bool Manager::showEditor(ContextId id, editor::EditorId editorId, editor::NodeId faceId) {
    if (!editors_.isFace(editorId, faceId)) return false;
    try {
        return contexts_.setScreen(id, std::make_unique<EditorScreen>(editors_, editorId, faceId));
    } catch (const std::bad_alloc&) { return false; }
}
#endif

control::Result Manager::handleControl(ContextId id, control::Action action) {
    Screen* screen = contexts_.getScreen(id);
    if (!screen) return control::Result::ignored();

    const control::Result result = screen->onControl(action);
    if (result.type == control::Result::Type::NextFace && !cycleGaugeFace(id, 1)) {
        return control::Result::ignored();
    }
    if (result.type == control::Result::Type::PreviousFace && !cycleGaugeFace(id, -1)) {
        return control::Result::ignored();
    }

    return result;
}

bool Manager::cycleGaugeFace(ContextId id, int offset) {
    const auto* screen = contexts_.getScreen(id);
    if (!screen) return false;
    const auto selection = screen->gaugeSelection();
    if (selection.packageId.empty() || selection.faceId.empty()) return false;

    FaceSummary next;
    return packages_.offsetFace(selection.packageId, selection.faceId, offset, next) &&
           showGauge(id, selection.packageId, next.id);
}

} // namespace mg::navigation
