#include <doctest/doctest.h>

#include <multigauge/editor/Editor.h>
#include <multigauge/editor/Manager.h>
#include <multigauge/io/Base64.h>
#include <multigauge/gauge/GaugeFace.h>
#include "MemoryFileSystem.h"
#include <multigauge/json/Json.h>
#include <multigauge/runtime/AssetManager.h>
#include <multigauge/package/Manager.h>

#include <map>
#include <set>

namespace {

using mg::test::MemoryFileSystem;

} // namespace

TEST_CASE("package metadata is optional except for name") {
    mg::ValueRegistry valueRegistry;
    struct MetadataCase {
        const char* json;
        const char* author;
        const char* description;
    };
    const MetadataCase cases[] = {
        {R"({"name":"Metadata","faces":[{"name":"Face","face":{}}]})", "", ""},
        {R"({"name":"Metadata","author":"","faces":[{"name":"Face","face":{}}]})", "", ""},
        {R"({"name":"Metadata","description":"","faces":[{"name":"Face","face":{}}]})", "", ""},
        {R"({"name":"Metadata","author":"A","description":"D","faces":[{"name":"Face","face":{}}]})", "A", "D"},
    };
    for (const auto& entry : cases) {
        MemoryFileSystem fs;
        mg::package::Manager packages(fs, "/data", valueRegistry);
        REQUIRE(packages.importPackage(entry.json).ok);
        mg::package::Manager restarted(fs, "/data", valueRegistry);
        REQUIRE(restarted.rebuildLibrary());
        REQUIRE(restarted.exportPackage("metadata").ok);
        std::vector<mg::PackageSummary> summaries;
        REQUIRE(restarted.listPackages(summaries));
        REQUIRE(summaries.size() == 1);
        CHECK(summaries.front().author == entry.author);
        CHECK(summaries.front().description == entry.description);

        mg::editor::Editor editor(valueRegistry);
        REQUIRE(editor.loadPackage(entry.json));
        CHECK(editor.packageInfo().name == "Metadata");
        REQUIRE(editor.setPackageInfo({"Changed", "", "Updated"}));
        REQUIRE(editor.undo());
        CHECK(editor.packageInfo().name == "Metadata");
    }

    for (const char* input : {
             R"({"faces":[{"name":"Face","face":{}}]})",
             R"({"name":"","faces":[{"name":"Face","face":{}}]})",
             R"({"name":null,"faces":[{"name":"Face","face":{}}]})",
             R"({"name":"P","author":null,"faces":[{"name":"Face","face":{}}]})",
             R"({"name":"P","description":7,"faces":[{"name":"Face","face":{}}]})",
             R"({"name":"P","extra":"unsupported","faces":[{"name":"Face","face":{}}]})"}) {
        MemoryFileSystem fs;
        mg::package::Manager packages(fs, "/data", valueRegistry);
        CHECK_FALSE(packages.importPackage(input).ok);
    }
}

TEST_CASE("package summary descriptions refresh on import rebuild and removal") {
    mg::ValueRegistry valueRegistry;
    MemoryFileSystem fs;
    mg::package::Manager packages(fs, "/data", valueRegistry);
    REQUIRE(packages.importPackage(R"({"name":"Metadata","author":"A","description":"first","faces":[{"name":"Face","face":{"children":[]}}]})").ok);
    std::vector<mg::PackageSummary> summaries;
    REQUIRE(packages.listPackages(summaries));
    REQUIRE(summaries.size() == 1);
    CHECK(summaries.front().description == "first");
    REQUIRE(fs.writeText("/data/packages/metadata/manifest.json",
        R"({"name":"Metadata","author":"A","description":"changed","faces":[{"id":"face","name":"Face"}],"assets":[]})"));
    REQUIRE(packages.rebuildLibrary());
    REQUIRE(packages.listPackages(summaries));
    REQUIRE(summaries.size() == 1);
    CHECK(summaries.front().description == "changed");
    REQUIRE(packages.removePackage("metadata").ok);
    REQUIRE(packages.listPackages(summaries));
    CHECK(summaries.empty());
}

TEST_CASE("editor package assets survive save load and history") {
    mg::ValueRegistry valueRegistry;
    mg::editor::Editor editor(valueRegistry);
    REQUIRE(editor.setAsset({"logo.png", "image/png", "AQID"}));
    REQUIRE(editor.assets().size() == 1);
    const std::string package = editor.exportPackage();
    CHECK(package.find("\"assets\"") != std::string::npos);

    mg::editor::Editor restored(valueRegistry);
    REQUIRE(restored.loadPackage(package));
    REQUIRE(restored.assets().size() == 1);
    CHECK(restored.assets().front().name == "logo.png");
    REQUIRE(editor.undo());
    CHECK(editor.assets().empty());
    REQUIRE(editor.redo());
    CHECK(editor.assets().front().data == "AQID");
}

TEST_CASE("editor refuses to remove an asset used by an image element") {
    mg::ValueRegistry valueRegistry;
    mg::editor::Editor editor(valueRegistry);
    REQUIRE(editor.loadPackage(
        R"({"name":"Package","author":"Author","description":"Test","assets":[{"name":"logo.png","mediaType":"image/png","data":"AQID"}],"faces":[{"name":"Face","face":{"children":[{"type":"image","path":"logo.png"}]}}]})"));
    CHECK_FALSE(editor.removeAsset("logo.png"));
    CHECK(editor.assets().size() == 1);
}

TEST_CASE("package manager installs and exports embedded assets") {
    mg::ValueRegistry valueRegistry;
    MemoryFileSystem fs;
    mg::package::Manager packages(fs, "/data", valueRegistry);
    const std::string input = R"({"name":"Package","author":"Author","description":"Test","assets":[{"name":"logo.png","mediaType":"image/png","data":"AQID"}],"faces":[{"name":"Face","face":{"children":[]}},{"name":"Second Face","face":{"children":[]}}]})";

    const mg::Result imported = packages.importPackage(input);
    REQUIRE(imported.ok);
    const auto stored = fs.files.find("/data/packages/package/assets/images/logo.png");
    REQUIRE(stored != fs.files.end());
    CHECK(stored->second == std::vector<uint8_t>{1, 2, 3});

    const mg::Result exported = packages.exportPackage("package");
    REQUIRE(exported.ok);
    const auto asset = exported.data.root().member("assets").element(0);
    std::string_view data;
    REQUIRE(asset.member("data").read(data));
    CHECK(data == "AQID");

    mg::FaceSummary adjacentFace;
    REQUIRE(packages.offsetFace("package", "face", 1, adjacentFace));
    CHECK(adjacentFace.id == "second-face");
    REQUIRE(packages.offsetFace("package", "second-face", -1, adjacentFace));
    CHECK(adjacentFace.id == "face");
    CHECK_FALSE(packages.offsetFace("package", "missing", 1, adjacentFace));

    const mg::Result legacyImported = packages.importPackage(
        R"({"name":"Legacy","author":"Author","description":"Test","faces":[{"name":"Face","face":{"children":[]}}]})"
    );
    REQUIRE(legacyImported.ok);
    const mg::Result legacyExported = packages.exportPackage("legacy");
    REQUIRE(legacyExported.ok);
    CHECK(legacyExported.data.root().member("assets").isArray());
    CHECK(legacyExported.data.root().member("assets").size() == 0);
}

TEST_CASE("asset manager resolves assets from an explicit package id") {
    MemoryFileSystem fs;
    mg::AssetManager assets(fs, "/data");

    REQUIRE(assets.writeAsset("package", "logo.png", "AQID"));
    CHECK(fs.files.contains("/data/packages/package/assets/images/logo.png"));
    REQUIRE(assets.writeAsset({}, "preview.png", "AQID"));
    CHECK(fs.files.contains("/assets/images/preview.png"));
    REQUIRE(assets.removeAsset("package", "logo.png"));
    CHECK_FALSE(fs.files.contains("/data/packages/package/assets/images/logo.png"));
}

TEST_CASE("package installation rollback preserves committed data and retries abandoned staging") {
    mg::ValueRegistry valueRegistry;
    const std::string input = R"({"name":"Safe","author":"A","description":"D","faces":[{"name":"Face","face":{}}]})";
    for (int fault = 0; fault < 5; ++fault) {
        MemoryFileSystem fs;
        mg::package::Manager manager(fs, "/data", valueRegistry);
        REQUIRE(manager.importPackage(input).ok);
        const auto original = fs.files;
        if (fault == 0) fs.writeBudget = 1;
        if (fault == 1) fs.failFlush = true;
        if (fault == 2) fs.failClose = true;
        if (fault == 3) fs.failRename = true;
        if (fault == 4) { fs.writeBudget = 1; fs.failRemove = true; }
        CHECK_FALSE(manager.importPackage(input).ok);
        fs.writeBudget.reset(); fs.failFlush = fs.failClose = fs.failRename = fs.failRemove = false;
        mg::package::Manager reboot(fs, "/data", valueRegistry);
        REQUIRE(reboot.rebuildLibrary());
        CHECK(reboot.exportPackage("safe").ok);
        for (const auto& [path, bytes] : original) {
            if (path != "/data/library.json") CHECK(fs.files.at(path) == bytes);
        }
        REQUIRE(reboot.importPackage(input).ok);
        CHECK(reboot.exportPackage("safe-2").ok);
    }
}
TEST_CASE("startup removes only marked uncommitted installs and reserves all occupied identifiers") {
    mg::ValueRegistry valueRegistry;
    MemoryFileSystem fs;
    REQUIRE(fs.writeText("/data/packages/orphan/.installing", ""));
    REQUIRE(fs.writeText("/data/packages/orphan/faces/face.json", "{}"));
    REQUIRE(fs.writeText("/data/packages/occupied/keep", "legacy data"));
    mg::package::Manager manager(fs, "/data", valueRegistry);
    REQUIRE(manager.rebuildLibrary());
    CHECK_FALSE(fs.exists("/data/packages/orphan"));
    CHECK(fs.exists("/data/packages/occupied/keep"));
    REQUIRE(manager.importPackage(R"({"name":"Occupied","author":"A","description":"","faces":[{"name":"F","face":{}}]})").ok);
    CHECK(manager.exportPackage("occupied-2").ok);
}

TEST_CASE("package policy rejects unreadable documents and invalid known properties") {
    mg::ValueRegistry valueRegistry;
    MemoryFileSystem fs;
    mg::ResourcePolicy policy;
    policy.maxDocumentBytes = 128;
    mg::package::Manager packages(fs, "/data", valueRegistry, policy);
    CHECK_FALSE(packages.importPackage(R"({"name":"P","author":"A","description":"","faces":[{"name":"F","face":{"children":[{"type":"text","text":27}]}}]})").ok);
    const auto text = std::string(200, 'x');
    CHECK_FALSE(packages.importPackage("{\"name\":\"P\",\"author\":\"A\",\"description\":\""+text+"\",\"faces\":[{\"name\":\"F\",\"face\":{}}]}").ok);
    CHECK(mg::json::parse(R"({"text":"brackets [] {}","a":[{}]})", 3).valid());
    CHECK_FALSE(mg::json::parse("[[[[]]]]", 3).valid());
}

TEST_CASE("face policy rejects excessive tree and aggregate tick work") {
    mg::ValueRegistry valueRegistry;
    mg::ResourcePolicy policy;
    policy.maxElements = 2;
    policy.maxTreeDepth = 1;
    mg::gauge::GaugeFace face(policy);
    auto tree = mg::json::parse(R"({"children":[{"type":"frame","children":[{"type":"text"}]}]})");
    CHECK_FALSE(face.load(tree.root(), &valueRegistry));
    auto ticks = mg::json::parse(R"({"children":[{"type":"radial","value":"engineRPM","parts":[{"type":"scale","ticks":{"root":{"divisions":2147483647}}}]}]})");
    CHECK_FALSE(face.load(ticks.root(), &valueRegistry));
}

#include "TextGraphicsContext.h"
#include <multigauge/context/Manager.h>
#include <multigauge/navigation/Manager.h>
#include <multigauge/graphics/UserPalette.h>

namespace {

struct PreviewGraphics : TextGraphicsContext {
    int calls = 0;
    int live = 0;
    int failAt = 0;
    mg::images::Image createNativeImage(const mg::graphics::rgba*, int w, int h) override {
        if (++calls == failAt) return {};
        ++live;
        return {w, h, this, [](void* owner) { --static_cast<PreviewGraphics*>(owner)->live; }};
    }
};

std::string previewPng() {
    std::vector<unsigned char> png;
    REQUIRE(lodepng::encode(png, std::vector<unsigned char>(16, 255), 2, 2) == 0);
    std::string encoded(mg::io::base64EncodedSize(png.size()) + 1, '\0');
    std::size_t written = 0;
    REQUIRE(mg::io::base64Encode(png.data(), png.size(), encoded.data(), encoded.size(), written));
    encoded.resize(written);
    return encoded;
}

std::string previewPackage(const std::string& png) {
    return R"({"name":"Preview","assets":[{"name":"preview.png","mediaType":"image/png","data":")" + png +
        R"("}],"faces":[{"name":"One","face":{"children":[{"type":"image","path":"preview.png"}]}},{"name":"Two","face":{"children":[{"type":"image","path":"preview.png"},{"type":"image","path":"preview.png"}]}}]})";
}

}

TEST_CASE("editor face preview owns native resources for only one active rendering binding") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    MemoryFileSystem fs;
    mg::graphics::UserPalette palette;
    PreviewGraphics first, second;
    mg::editor::Manager editors(valueRegistry);
    mg::package::Manager packages(fs, "/data", valueRegistry);
    mg::context::Manager contexts(fs, "/data", palette, valueRegistry, unitPreferences);
    mg::navigation::Manager navigation(contexts, packages, valueRegistry, editors);
    const auto editor = editors.create();
    const auto png = previewPng();
    REQUIRE(editors.loadPackage(editor, previewPackage(png)).ok);
    const auto a = contexts.add(first), b = contexts.add(second);
    const auto one = editors.faceAt(editor, 0), two = editors.faceAt(editor, 1);
    REQUIRE(navigation.showEditor(a, editor, one));
    CHECK(first.live == 1);
    CHECK_FALSE(navigation.showEditor(b, editor, one));
    CHECK_FALSE(contexts.hasScreen(b));
    CHECK(second.live == 0);
    CHECK(first.live == 1);
    REQUIRE(navigation.showEditor(a, editor, one)); // same-context replacement
    REQUIRE(navigation.showEditor(b, editor, two));
    CHECK(first.live == 1);
    CHECK(second.live == 2);
    auto* old = contexts.getScreen(b);
    CHECK_FALSE(navigation.showEditor(b, editor, one));
    CHECK(contexts.getScreen(b) == old);
    CHECK(first.live == 1);
    CHECK(second.live == 2);

    REQUIRE(contexts.remove(a));
    CHECK(first.live == 0);
    CHECK(second.live == 2);
    REQUIRE(editors.removeFace(editor, two).ok);
    CHECK(second.live == 0);
    contexts.frame({}, {});
    REQUIRE(navigation.showEditor(b, editor, one));
    CHECK(second.live == 1);
    REQUIRE(editors.destroy(editor));
    CHECK(second.live == 0);
    contexts.frame({}, {});
    REQUIRE(contexts.remove(b));
    CHECK(second.live == 0);
}

TEST_CASE("editor preview failure cleans partial resources and retries failed revisions") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    MemoryFileSystem fs;
    mg::graphics::UserPalette palette;
    PreviewGraphics first, second;
    mg::editor::Manager editors(valueRegistry);
    mg::package::Manager packages(fs, "/data", valueRegistry);
    mg::context::Manager contexts(fs, "/data", palette, valueRegistry, unitPreferences);
    mg::navigation::Manager navigation(contexts, packages, valueRegistry, editors);
    const auto png = previewPng();
    const auto editor = editors.create();
    REQUIRE(editors.loadPackage(editor, previewPackage(png)).ok);
    const auto a = contexts.add(first), b = contexts.add(second);
    const auto one = editors.faceAt(editor, 0), two = editors.faceAt(editor, 1);

    fs.writeBudget = 0;
    CHECK_FALSE(navigation.showEditor(a, editor, one));
    CHECK_FALSE(contexts.hasScreen(a));
    CHECK(first.live == 0);
    fs.writeBudget.reset();
    REQUIRE(navigation.showEditor(a, editor, one));
    auto* original = contexts.getScreen(a);
    first.failAt = first.calls + 2;
    CHECK_FALSE(navigation.showEditor(a, editor, two));
    CHECK(contexts.getScreen(a) == original);
    CHECK(first.live == 1);
    REQUIRE(navigation.showEditor(b, editor, two));
    CHECK(second.live == 2);

    REQUIRE(editors.setFaceName(editor, one, "Renamed").ok);
    first.failAt = first.calls + 1;
    contexts.frame({}, {});
    CHECK(first.live == 0);
    CHECK(second.live == 2);
    const int failedCalls = first.calls;
    contexts.frame({}, {});
    CHECK(first.calls == failedCalls + 1);
    CHECK(first.live == 1);
    contexts.clear();
    CHECK(first.live == 0);
    CHECK(second.live == 0);
}

TEST_CASE("recreated editor face IDs cannot let a stale preview release another backend's resources") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    MemoryFileSystem fs;
    mg::graphics::UserPalette palette;
    PreviewGraphics first, second;
    mg::editor::Manager editors(valueRegistry);
    mg::package::Manager packages(fs, "/data", valueRegistry);
    mg::context::Manager contexts(fs, "/data", palette, valueRegistry, unitPreferences);
    mg::navigation::Manager navigation(contexts, packages, valueRegistry, editors);
    const auto editor = editors.create();
    const auto package = previewPackage(previewPng());
    REQUIRE(editors.loadPackage(editor, package).ok);
    const auto one = editors.faceAt(editor, 0);
    const auto a = contexts.add(first), b = contexts.add(second);
    REQUIRE(navigation.showEditor(a, editor, one));
    CHECK(first.live == 1);
    REQUIRE(editors.loadPackage(editor, package).ok);
    CHECK(editors.faceAt(editor, 0) == one);
    CHECK(first.live == 0);
    REQUIRE(navigation.showEditor(b, editor, one));
    CHECK(second.live == 1);
    contexts.frame({}, {});
    CHECK(first.live == 0);
    REQUIRE(contexts.remove(a));
    CHECK(second.live == 1);
    REQUIRE(contexts.remove(b));
    CHECK(second.live == 0);
}

TEST_CASE("navigation releases candidate images and restores the previous face or empty fallback") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    struct Images : TextGraphicsContext {
        int calls = 0, live = 0, peak = 0, failAt = 0;
        bool failAll = false;
        mg::images::Image createNativeImage(const mg::graphics::rgba*, int w, int h) override {
            ++calls;
            if (failAll || calls == failAt) return {};
            ++live; peak = std::max(peak, live);
            return {w,h,this,[](void* p) { --static_cast<Images*>(p)->live; }};
        }
    } graphics;
    MemoryFileSystem fs;
    std::vector<unsigned char> png;
    REQUIRE(lodepng::encode(png, std::vector<unsigned char>(16,255), 2,2) == 0);
    REQUIRE(fs.writeBytes("/assets/images/p.png", png.data(), png.size()));
    mg::graphics::UserPalette palette;
    mg::package::Manager packages(fs, "/data", valueRegistry);
    mg::context::Manager contexts(fs, "/data", palette, valueRegistry, unitPreferences);
    mg::editor::Manager editors(valueRegistry);
    mg::navigation::Manager navigation(contexts, packages, valueRegistry, editors);
    const auto id = contexts.add(graphics);
    const std::string single = R"({"children":[{"type":"image","path":"p.png"}]})";
    const std::string two = R"({"children":[{"type":"image","path":"p.png"},{"type":"image","path":"p.png"}]})";
    REQUIRE(navigation.showGauge(id, single));
    auto* original = contexts.getScreen(id);
    CHECK(graphics.live == 1);
    graphics.failAt = graphics.calls + 2;
    CHECK_FALSE(navigation.showGauge(id, two));
    CHECK(contexts.getScreen(id) == original);
    CHECK(graphics.live == 1);
    CHECK(graphics.peak == 1); // old resource released before any candidate resource
    graphics.failAll = true;
    CHECK_FALSE(navigation.showGauge(id, single));
    CHECK_FALSE(contexts.hasScreen(id));
    CHECK(graphics.live == 0);
    graphics.failAll = false;
    CHECK(navigation.showGauge(id, single));
}

TEST_CASE("every persisted installation checkpoint reconstructs as absent or fully committed") {
    mg::ValueRegistry valueRegistry;
    const std::string input = R"({"name":"Checkpoint","author":"A","description":"D","faces":[{"name":"One","face":{"children":[]}},{"name":"Two","face":{}}]})";
    MemoryFileSystem fs;
    mg::package::Manager manager(fs, "/data", valueRegistry);
    REQUIRE(manager.importPackage(input).ok);
    std::vector<MemoryFileSystem> images;
    fs.checkpoint = [&] {
        images.push_back(fs);
        images.back().checkpoint = {};
    };
    REQUIRE(manager.importPackage(input).ok);
    fs.checkpoint = {};
    REQUIRE(images.size() > 8);
    for (auto& image : images) {
        const bool published = image.exists("/data/packages/checkpoint-2/manifest.json");
        mg::package::Manager restarted(image, "/data", valueRegistry);
        REQUIRE(restarted.rebuildLibrary());
        REQUIRE(restarted.exportPackage("checkpoint").ok);
        CHECK(restarted.exportPackage("checkpoint-2").ok == published);
        if (published) {
            auto result = restarted.exportPackage("checkpoint-2");
            CHECK(result.data.root().member("faces").size() == 2);
        }
    }
}

TEST_CASE("duplicate children and direct property callbacks cannot bypass tree budgets") {
    mg::ValueRegistry valueRegistry;
    mg::ResourcePolicy policy;
    policy.maxElements = 1;
    mg::gauge::GaugeFace face(policy);
    auto duplicate = mg::json::parse(R"({"children":[],"children":[{"type":"text"},{"type":"text"}]})");
    CHECK_FALSE(face.load(duplicate.root(), &valueRegistry));
    auto array = mg::json::parse(R"([{"type":"text"},{"type":"text"}])");
    CHECK_FALSE(face.setProperty("children", array.root(), &valueRegistry));
}

TEST_CASE("a late publication error cannot roll back an already visible manifest") {
    mg::ValueRegistry valueRegistry;
    MemoryFileSystem fs;
    mg::package::Manager manager(fs, "/data", valueRegistry);
    fs.failRenameAfterCommit = true;
    REQUIRE(manager.importPackage(R"({"name":"Late","author":"A","description":"","faces":[{"name":"F","face":{}}]})").ok);
    fs.failRenameAfterCommit = false;
    mg::package::Manager restarted(fs, "/data", valueRegistry);
    REQUIRE(restarted.rebuildLibrary());
    CHECK(restarted.exportPackage("late").ok);
}

TEST_CASE("embedded tick boundary and portable override preserve reasonable faces") {
    mg::ValueRegistry valueRegistry;
    const auto embedded = mg::ResourcePolicy::embedded();
    CHECK(embedded.maxTickWork == 2048);
    CHECK(mg::ResourcePolicy{}.maxTickWork == 65536);
    for (int work : {64,128,256,512,1024,2048,2049,4096}) {
        const auto definition = mg::json::parse(std::string(R"({"children":[{"type":"radial","value":"engineRPM","parts":[{"type":"scale","ticks":{"root":{"divisions":)") + std::to_string(work-1) + R"(}}}]}]})");
        mg::gauge::GaugeFace face(embedded);
        CHECK(face.load(definition.root(), &valueRegistry) == (work <= 2048));
        auto override = embedded;
        override.maxTickWork = 4096;
        mg::gauge::GaugeFace larger(override);
        CHECK(larger.load(definition.root(), &valueRegistry));
    }
}
