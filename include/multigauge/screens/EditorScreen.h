#pragma once

#include <memory>

#include <multigauge/editor/Manager.h>
#include <multigauge/gauge/GaugeFace.h>
#include <multigauge/screens/Screen.h>

namespace mg {
namespace editor { class Manager; class Preview; }

class EditorScreen : public Screen {
public:
    //----------[ CTOR + DTOR ]----------//

    /// Borrows the editor manager, which must outlive this screen.
    /// One active preview per editor face is allowed across contexts.
    EditorScreen(
        editor::Manager& editors,
        editor::EditorId editorId = editor::EditorId{},
        editor::NodeId faceId = 0
    );

    ~EditorScreen() override;

    //----------[ FACE ]----------//

    void setFace(editor::EditorId editorId, editor::NodeId faceId);

    //----------[ LIFECYCLE ]----------//

    bool prepare(context::Context& ctx) override;
    void releaseResources() noexcept override;

    void update(context::Context& ctx, std::chrono::microseconds delta) override;
    void draw(context::Context& ctx, graphics::Graphics& g) override;

private:
    gauge::GaugeFace* resolveFace() const;

private:
    editor::Manager& editors;
    editor::EditorId editorId{};
    editor::NodeId faceId = 0;
    std::unique_ptr<editor::Preview> preview;
    bool ready = false;

};

}
