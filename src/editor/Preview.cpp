#include "Preview.h"

#include <multigauge/context/Context.h>
#include <multigauge/editor/Editor.h>
#include <multigauge/editor/Manager.h>
#include <multigauge/gauge/GaugeFace.h>

#include <algorithm>

namespace mg::editor {

bool Preview::syncAssets(Editor& editor, AssetManager& assets) {
    const auto& editorAssets = editor.assets();
    std::vector<Editor::AssetChange> changes;
    bool fullSync = appliedAssetRevision == invalidRevision ||
                    !editor.assetChangesSince(appliedAssetRevision, changes);
    if (!fullSync) {
        fullSync = std::any_of(changes.begin(), changes.end(), [](const auto& change) {
            return change.kind == Editor::AssetChange::Kind::Reset;
        });
    }

    if (fullSync) {
        for (const std::string& name : stagedAssetNames) {
            const auto current = std::find_if(editorAssets.begin(), editorAssets.end(), [&](const auto& asset) {
                return asset.name == name;
            });
            if (current == editorAssets.end()) (void)assets.removeAsset({}, name);
        }
        stagedAssetNames.clear();
        for (const auto& asset : editorAssets) {
            if (!assets.writeAsset({}, asset.name, asset.data)) return false;
            stagedAssetNames.push_back(asset.name);
        }
    } else {
        for (const auto& change : changes) {
            if (change.kind == Editor::AssetChange::Kind::Remove) {
                (void)assets.removeAsset({}, change.name);
                stagedAssetNames.erase(std::remove(stagedAssetNames.begin(), stagedAssetNames.end(), change.name),
                                       stagedAssetNames.end());
            } else if (change.kind == Editor::AssetChange::Kind::Upsert) {
                const auto asset = std::find_if(editorAssets.begin(), editorAssets.end(), [&](const auto& current) {
                    return current.name == change.name;
                });
                if (asset == editorAssets.end() || !assets.writeAsset({}, asset->name, asset->data)) return false;
                if (std::find(stagedAssetNames.begin(), stagedAssetNames.end(), asset->name) == stagedAssetNames.end()) {
                    stagedAssetNames.push_back(asset->name);
                }
            }
        }
    }
    return true;
}

void Preview::release(Manager& editors) noexcept {
    if (auto* editor = editors.find(activeEditor)) {
        const auto index = editor->faceIndex(activeFace);
        if (index != Editor::Append) {
            auto& entry = editor->faces_[index];
            if (entry.previewOwner == this) {
                entry.face->releaseResources();
                entry.previewOwner = nullptr;
            }
        }
    }
    activeEditor = {};
    activeFace = 0;
    appliedAssetRevision = invalidRevision;
    appliedRevision = invalidRevision;
}

bool Preview::prepare(Manager& editors, context::Context& context, EditorId editorId, NodeId faceId) {
    if (editorId != activeEditor || faceId != activeFace) release(editors);
    auto* editor = editors.find(editorId);
    const auto index = editor ? editor->faceIndex(faceId) : Editor::Append;
    if (index == Editor::Append) {
        release(editors);
        return false;
    }

    auto& entry = editor->faces_[index];
    if (entry.previewOwner != this) {
        // History or package replacement can recreate a face with the same ID.
        release(editors);
        if (entry.previewOwner) return false;
        entry.previewOwner = this;
        activeEditor = editorId;
        activeFace = faceId;
    }

    const auto assetRevision = editor->assetRevision();
    const auto revision = editor->revision();
    if (assetRevision == appliedAssetRevision && revision == appliedRevision) return true;

    auto& assets = context.getAssetManager();
    try {
        if ((assetRevision == appliedAssetRevision || syncAssets(*editor, assets)) &&
            entry.face->init({}, assets, context.getGraphicsContext())) {
            appliedAssetRevision = assetRevision;
            appliedRevision = revision;
            return true;
        }
    } catch (...) {}

    entry.face->releaseResources();
    appliedAssetRevision = invalidRevision;
    appliedRevision = invalidRevision;
    return false;
}

} // namespace mg::editor
