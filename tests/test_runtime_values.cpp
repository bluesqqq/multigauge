#include <doctest/doctest.h>

#include "MemoryFileSystem.h"
#include "TextGraphicsContext.h"

#include <multigauge/Runtime.h>
#include <multigauge/text/EmbeddedText.h>
#include <multigauge/value/ValueRef.h>

#include <algorithm>
#include <memory>

namespace {
class Clock final : public mg::io::Time {
public:
    std::chrono::microseconds elapsed() const override { return now; }
    std::chrono::microseconds now{};
};

class ProbeGraphics final : public TextGraphicsContext {
public:
    void clear(mg::graphics::rgba color) override { background = color; }
    mg::graphics::rgba background{};
    bool drew(std::string_view value) const {
        return std::any_of(draws.begin(), draws.end(), [&](const auto& draw) {
            return draw.text.find(value) != std::string::npos;
        });
    }
};

std::string package(std::string_view id) {
    std::string face = R"({"name":"Independent","faces":[{"name":"Main","face":{
        "bgColor":{"type":"value","id":"CUSTOM","timeline":{"keyframes":[
            {"pos":0,"color":{"type":"user","slot":"primary"}},{"pos":1,"color":"#FFFFFFFF"}]}},
        "children":[
          {"type":"text","layout":{"width":{"mode":"grow"},"height":{"mode":"fixed","value":40}},
           "text":"{engineCoolantTemp.0} {engineCoolantTemp=0.0} {CUSTOM.0}","paint":{"pt":12,"color":"#FFFFFFFF"}},
          {"type":"radial","value":"CUSTOM","layout":{"width":{"mode":"grow"},"height":{"mode":"grow"}},
           "parts":[{"type":"needle","paint":{"stroke":"#FFFFFFFF"}},{"type":"scale","ticks":{"root":{"divisions":4,"paint":{"fill":"#FFFFFFFF"}}}}]},
          {"type":"graph","value":{"id":"CUSTOM","min":0,"max":100},"seconds":1,"graphColor":"#FFFFFFFF",
            "layout":{"width":{"mode":"grow"},"height":{"mode":"grow"}}}
        ]}}]})";
    for (std::size_t pos = face.find("CUSTOM"); pos != std::string::npos; pos = face.find("CUSTOM", pos + id.size()))
        face.replace(pos, 6, id);
    return face;
}
void preferredTemperature(mg::Runtime& runtime, mg::UnitIndex unit) {
    auto selection = runtime.unitPreferences().snapshot();
    const auto types = mg::UnitType::all();
    for (std::size_t index = 0; index < types.size(); ++index)
        if (types[index] == &mg::temperature) selection[index] = unit;
    REQUIRE(runtime.unitPreferences().apply(selection));
}
}

TEST_CASE("independent runtime values, preferences, package admission and rendering") {
    mg::test::MemoryFileSystem fsA, fsB;
    Clock clockA, clockB;
    ProbeGraphics graphicsA, graphicsB;
    REQUIRE(graphicsA.resize(240, 240));
    REQUIRE(graphicsB.resize(240, 240));
    mg::Runtime a(fsA, clockA, {.dataRoot = "/a"});
    auto b = std::make_unique<mg::Runtime>(fsB, clockB, mg::RuntimeConfig{.dataRoot = "/b"});
    REQUIRE(a.init());
    REQUIRE(b->init());

    REQUIRE(a.sensors().defineUserValue({"aValue", "A value", "percentage", 0, 100}).ok);
    REQUIRE(b->sensors().defineUserValue({"bValue", "B value", "percentage", 0, 100}).ok);
    const auto handleA = a.values().resolve("aValue");
    const auto handleB = b->values().resolve("bValue");
    REQUIRE(handleA.valid());
    REQUIRE(handleB.valid());
    CHECK(handleA == handleB); // The same bits belong to different registries.
    CHECK_FALSE(a.values().resolve("bValue").valid());
    CHECK_FALSE(b->values().resolve("aValue").valid());

    REQUIRE(a.values().set(handleA, 0));
    REQUIRE(b->values().set(handleB, 100));
    REQUIRE(a.values().set(mg::BuiltInValue::engineCoolantTemp, 20));
    REQUIRE(b->values().set(mg::BuiltInValue::engineCoolantTemp, 40));
    preferredTemperature(a, 1);
    preferredTemperature(*b, 2);
    REQUIRE(a.setUserColor(0, {255, 0, 0, 255}));
    REQUIRE(b->setUserColor(0, {0, 0, 255, 255}));

    const auto packageA = package("aValue"), packageB = package("bValue");
    REQUIRE(a.packages().importPackage(packageA).ok);
    REQUIRE(b->packages().importPackage(packageB).ok);
    CHECK_FALSE(a.packages().importPackage(packageB).ok);
    CHECK_FALSE(b->packages().importPackage(packageA).ok);
    const auto contextA = a.contexts().add(graphicsA), contextB = b->contexts().add(graphicsB);
    REQUIRE(a.navigation().showGauge(contextA, "independent", "main"));
    REQUIRE(b->navigation().showGauge(contextB, "independent", "main"));
    clockA.now = std::chrono::milliseconds(16);
    clockB.now = std::chrono::milliseconds(16);
    a.frame();
    b->frame();
    CHECK(graphicsA.drew("68F"));
    CHECK(graphicsA.drew("20C"));
    CHECK(graphicsA.drew("0%"));
    CHECK(graphicsB.drew("313K"));
    CHECK(graphicsB.drew("40C"));
    CHECK(graphicsB.drew("100%"));
    CHECK(graphicsA.background.toHex() == mg::graphics::rgba("#FF0000FF").toHex());
    CHECK(graphicsB.background.toHex() == mg::graphics::rgba("#FFFFFFFF").toHex());
    CHECK_FALSE(graphicsA.lines.empty());
    CHECK_FALSE(graphicsB.lines.empty());
    CHECK_FALSE(graphicsA.rectangles.empty());
    CHECK_FALSE(graphicsB.rectangles.empty());

    REQUIRE(b->values().set(handleB, 0));
    b->frame();
    CHECK(graphicsB.background.toHex() == mg::graphics::rgba("#0000FFFF").toHex());

#if MG_BUILD_EDITOR
    const auto editorA = a.editors().create(), editorB = b->editors().create();
    REQUIRE(a.editors().loadPackage(editorA, packageA).ok);
    REQUIRE(b->editors().loadPackage(editorB, packageB).ok);
    CHECK_FALSE(b->editors().loadPackage(editorB, packageA).ok);
    auto listA = a.editors().listValueIDs(editorA);
    auto listB = b->editors().listValueIDs(editorB);
    REQUIRE(listA.ok);
    REQUIRE(listB.ok);
    CHECK(listA.data.toString().find("aValue") != std::string::npos);
    CHECK(listA.data.toString().find("bValue") == std::string::npos);
    CHECK(listB.data.toString().find("bValue") != std::string::npos);
    const auto faceA = a.editors().faceAt(editorA, 0);
    const auto faceB = b->editors().faceAt(editorB, 0);
    REQUIRE(a.editors().setFaceProperties(editorA, faceA, {{"bgColor.id", "\"aValue\""}}).ok);
    CHECK_FALSE(b->editors().setFaceProperties(editorB, faceB, {{"bgColor.id", "\"aValue\""}}).ok);
    REQUIRE(a.editors().mutateFaceCollection(editorA, faceA, "bgColor.timeline.keyframes",
        R"({"action":"update","index":0,"updates":[{"path":"color","value":{"type":"value","id":"aValue"}}]})").ok);
    REQUIRE(a.editors().getFaceCollectionItemInspector(editorA, faceA, "bgColor.timeline.keyframes", 0).ok);
    REQUIRE(a.editors().undo(editorA));
    REQUIRE(a.editors().redo(editorA));
    REQUIRE(a.editors().copyFace(editorA, faceA).ok);
    REQUIRE(a.editors().pasteFace(editorA).ok);
    REQUIRE(a.editors().exportPackage(editorA).ok);
    REQUIRE(b->editors().exportPackage(editorB).ok);
    REQUIRE(a.navigation().showEditor(contextA, editorA, a.editors().faceAt(editorA, 0)));
    REQUIRE(b->navigation().showEditor(contextB, editorB, faceB));
    a.frame();
    b->frame();
#endif

    b->shutdown();
    REQUIRE(b->init());
    CHECK(b->contexts().count() == 0);
    CHECK_FALSE(b->values().resolve("bValue").valid()); // This definition was never saved.
    CHECK(b->unitPreferences().snapshot() == mg::UnitPreferences::Selection{});
    b.reset();
    CHECK(a.values().value(handleA) == 0);
    REQUIRE(a.values().set(handleA, 30));
    graphicsA.draws.clear();
    clockA.now += std::chrono::milliseconds(16);
    a.frame();
    CHECK(graphicsA.drew("30%"));
    CHECK(graphicsA.drew("68F"));
}

TEST_CASE("value registry context is explicit for compact references and text cache rebinding") {
    mg::ValueRegistry a, b;
    mg::UnitPreferences preferences;
    const auto first = a.add("custom", "First", mg::percentage, 0, 100);
    const auto second = b.add("custom", "Second", mg::percentage, 0, 100);
    CHECK(first == second);
    REQUIRE(a.set(first, 10));
    REQUIRE(b.set(second, 90));
    static_assert(sizeof(mg::ValueRef) == sizeof(mg::ValueHandle));
    const auto document = mg::json::parse("\"custom\"");
    mg::ValueRef ref;
    CHECK_FALSE(mg::decodeAny(document.root(), ref));
    REQUIRE(mg::decodeAny(document.root(), ref, &a));
    CHECK(ref.name(a) == "First");
    mg::ValueRef other;
    REQUIRE(mg::decodeAny(document.root(), other, &b));
    CHECK(other.name(b) == "Second");
    auto outputDocument = mg::json::object();
    auto outputWriter = outputDocument.writer();
    CHECK_FALSE(mg::encodeAny(outputWriter, ref));
    REQUIRE(mg::encodeAny(outputWriter, ref, &a));
    CHECK(outputDocument.toString() == "\"custom\"");

    mg::text::EmbeddedText text("{custom.0}");
    std::array<char, 64> buffer{};
    mg::text::TextBuffer output(buffer.data(), buffer.size());
    REQUIRE(text.render(output, a, preferences));
    CHECK(output.view() == "10%");
    REQUIRE(text.render(output, b, preferences));
    CHECK(output.view() == "90%");
    REQUIRE(b.remove(second));
    const mg::ValueRef stale(b, second);
    CHECK_FALSE(stale.handle().valid());
    REQUIRE(text.render(output, b, preferences));
    CHECK(output.view() == "{custom.0}");
    REQUIRE(text.render(output, a, preferences));
    CHECK(output.view() == "10%");

    const auto nullValue = mg::json::parse("null");
    REQUIRE(mg::decodeAny(nullValue.root(), ref));
    CHECK_FALSE(ref.exists(a));
    auto nullDocument = mg::json::object();
    auto nullWriter = nullDocument.writer();
    REQUIRE(mg::encodeAny(nullWriter, ref));
    CHECK(nullDocument.root().isNull());
}

TEST_CASE("runtime installed storage is independent under distinct roots on a shared filesystem") {
    mg::test::MemoryFileSystem fs;
    Clock clockA, clockB;
    mg::Runtime a(fs, clockA, {.dataRoot = "/one"});
    mg::Runtime b(fs, clockB, {.dataRoot = "/two"});
    REQUIRE(a.init());
    REQUIRE(b.init());
    REQUIRE(a.sensors().defineUserValue({"first", "First", "percentage", 0, 100}).ok);
    REQUIRE(b.sensors().defineUserValue({"second", "Second", "percentage", 0, 100}).ok);
    REQUIRE(a.sensors().save());
    REQUIRE(b.sensors().save());
    REQUIRE(a.packages().importPackage(package("first")).ok);
    REQUIRE(b.packages().importPackage(package("second")).ok);
    CHECK(a.packages().exportPackage("independent").data.toString().find("first") != std::string::npos);
    CHECK(b.packages().exportPackage("independent").data.toString().find("second") != std::string::npos);
    REQUIRE(a.packages().removePackage("independent").ok);
    CHECK(b.packages().exportPackage("independent").ok);
    CHECK(fs.exists("/one/sensors.json"));
    CHECK(fs.exists("/two/sensors.json"));
}
