#include <multigauge/screens/EditorScreen.h>

#include "../editor/Preview.h"

#include <multigauge/editor/Editor.h>
#include <multigauge/editor/Manager.h>
#include <multigauge/context/Context.h>

namespace mg {

EditorScreen::EditorScreen(
    editor::Manager& editors,
    editor::EditorId editorId,
    editor::NodeId faceId
) : editors(editors),
    editorId(editorId),
    faceId(faceId),
    preview(std::make_unique<editor::Preview>()) {}

EditorScreen::~EditorScreen() { releaseResources(); }

void EditorScreen::setFace(editor::EditorId editor, editor::NodeId face) {
    if (editorId == editor && faceId == face) return;
    releaseResources();
    editorId = editor;
    faceId = face;
}

gauge::GaugeFace* EditorScreen::resolveFace() const {
    return editors.getFace(editorId, faceId);
}

bool EditorScreen::prepare(context::Context& ctx) {
    ready = preview->prepare(editors, ctx, editorId, faceId);
    return ready;
}

void EditorScreen::releaseResources() noexcept {
    preview->release(editors);
    ready = false;
}

void EditorScreen::update(context::Context& ctx, std::chrono::microseconds delta) {
    if (prepare(ctx)) resolveFace()->update(delta, ctx.values());
}

void EditorScreen::draw(context::Context& ctx, graphics::Graphics& g) {
    if (auto* face = ready ? resolveFace() : nullptr) {
        face->layout(g);
        face->draw(g);
    } else {
        g.fillAll(ctx.getBackgroundColor());
    }
}

} // namespace mg
