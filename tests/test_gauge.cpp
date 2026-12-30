#include <doctest/doctest.h>
#include "ClayTestContext.h"

#include <multigauge/editor/Manager.h>
#include <multigauge/editor/Editor.h>
#include <multigauge/gauge/GaugeFace.h>
#include <multigauge/gauge/elements/CustomElement.h>
#include <multigauge/gauge/elements/FrameElement.h>
#include <multigauge/gauge/elements/Graph.h>
#include <multigauge/gauge/elements/Horizon.h>
#include <multigauge/gauge/elements/Radial.h>
#include <multigauge/gauge/elements/primitives/CircleElement.h>
#include <multigauge/gauge/elements/primitives/ImageElement.h>
#include <multigauge/gauge/elements/primitives/RectangleElement.h>
#include <multigauge/gauge/elements/primitives/TextElement.h>
#include <multigauge/gauge/ticks/RootTick.h>
#include <multigauge/gauge/ticks/SubTick.h>
#include <multigauge/gauge/ticks/TickList.h>
#include <multigauge/graphics/Graphics.h>
#include <multigauge/graphics/TextPaint.h>
#include <multigauge/graphics/colors/ColorTimeline.h>
#include <multigauge/graphics/colors/StaticColor.h>
#include <multigauge/graphics/colors/TimeColor.h>
#include <multigauge/graphics/colors/UserColor.h>
#include <multigauge/graphics/colors/ValueColor.h>
#include <multigauge/value/ValueView.h>

#include <string>
#include <string_view>
#include <vector>

namespace {

int destroyedImageCount = 0;

void destroyTestImage(void*) {
    ++destroyedImageCount;
}

mg::gauge::NodeHandle readHandle(mg::json::Reader value) {
    std::uint64_t slot = 0;
    std::uint64_t generation = 0;
    if (!value.isObject() || !value.member("slot").read(slot) ||
        !value.member("generation").read(generation)) {
        return mg::gauge::NodeHandle::invalid();
    }
    return mg::gauge::NodeHandle::make(static_cast<std::uint32_t>(slot),
                                       static_cast<std::uint32_t>(generation));
}

TEST_CASE("gauge face owns a handle-based hierarchy") {
    mg::gauge::GaugeFace face;
    const auto root = face.createElement("root");
    const auto first = face.createElement("first");
    const auto second = face.createElement("second");

    CHECK(face.moveElement(first, root, 0));
    CHECK(face.moveElement(second, root, 0));
    CHECK(face.parentOf(first) == root);
    CHECK(face.parentOf(second) == root);
    const auto* secondElement = face.get(second);
    REQUIRE(secondElement != nullptr);
    const char* secondType = secondElement->typeId();
    REQUIRE(secondType != nullptr);
    CHECK(std::string_view(secondType) == "second");

    CHECK(face.moveElement(second, mg::gauge::NodeHandle::invalid(), 0));
    CHECK(face.parentOf(second) == mg::gauge::NodeHandle::invalid());
}

TEST_CASE("gauge rejects cycles and invalidates deleted handles") {
    mg::gauge::GaugeFace face;
    const auto root = face.createElement("root");
    const auto child = face.createElement("child");

    CHECK(face.moveElement(child, root, 0));
    CHECK_FALSE(face.moveElement(root, child, 0));
    CHECK(face.deleteElement(root));
    CHECK(face.get(root) == nullptr);
    CHECK(face.get(child) == nullptr);
}

TEST_CASE("gauge reorders roots and preserves unknown element type IDs") {
    mg::ValueRegistry valueRegistry;
    mg::gauge::GaugeFace face;
    const auto first = face.createElement("first");
    const auto second = face.createElement("second");
    REQUIRE(face.moveElement(second, mg::gauge::NodeHandle::invalid(), 0));

    std::vector<std::string_view> roots;
    face.forEachRoot([&](mg::gauge::NodeHandle, const mg::gauge::Element& element) {
        roots.emplace_back(element.typeId());
    });
    REQUIRE(roots.size() == 2);
    CHECK(roots[0] == "second");
    CHECK(roots[1] == "first");

    REQUIRE(face.deleteElement(first));
    CHECK(face.get(first) == nullptr);
    const auto replacement = face.createElement("replacement");
    CHECK(replacement != first);
    CHECK(face.get(first) == nullptr);
    REQUIRE(face.get(replacement) != nullptr);
    CHECK(std::string_view(face.get(replacement)->typeId()) == "replacement");

    mg::gauge::Element::OwnedElement decoded;
    {
        const auto unknown = mg::json::parse(R"({"type":"plugin-element","layout":{}})");
        REQUIRE(unknown.valid());
        REQUIRE(mg::decodeAny(unknown.root(), decoded, &valueRegistry));
    }
    REQUIRE(decoded != nullptr);
    CHECK(std::string_view(decoded->typeId()) == "plugin-element");

    auto encoded = mg::json::object();
    auto encodedWriter = encoded.writer();
    REQUIRE(mg::encodeAny(encodedWriter, decoded, &valueRegistry));
    std::string_view encodedType;
    REQUIRE(encoded.root().member("type").read(encodedType));
    CHECK(encodedType == "plugin-element");
}

TEST_CASE("gauge face exposes Clay layout properties") {
    mg::gauge::GaugeFace face;

    CHECK(face.typeId() == nullptr);
    CHECK(face.findProperty("bgColor") != nullptr);
    CHECK(face.findProperty("layout") != nullptr);
}

class RecordingGraphicsContext final : public mg::graphics::GraphicsContext {
public:
    struct RoundedRect {
        int x;
        int y;
        int width;
        int height;
        float radius;
    };

    std::vector<RoundedRect> roundedRects;
    std::vector<mg::graphics::rgba> clears;

    void clear(mg::graphics::rgba color) override { clears.push_back(color); }
    void pixel(int, int, mg::graphics::rgba) override {}
    void line(int, int, int, int, mg::graphics::rgba, float) override {}
    void rect(int, int, int, int, mg::graphics::rgba) override {}
    void strokeRect(int, int, int, int, mg::graphics::rgba, float) override {}
    void roundRect(int x, int y, int width, int height, float radius, mg::graphics::rgba) override {
        roundedRects.push_back({x, y, width, height, radius});
    }
    void roundRect(int, int, int, int, float, float, float, float, mg::graphics::rgba) override {}
    void strokeRoundRect(int, int, int, int, float, mg::graphics::rgba, float) override {}
    void strokeRoundRect(int, int, int, int, float, float, float, float, mg::graphics::rgba, float) override {}
    void circle(int, int, int, mg::graphics::rgba) override {}
    void strokeCircle(int, int, int, mg::graphics::rgba, float) override {}
    void ellipse(int, int, int, int, mg::graphics::rgba) override {}
    void strokeEllipse(int, int, int, int, mg::graphics::rgba, float) override {}
    void ring(int, int, int, int, mg::graphics::rgba) override {}
    void strokeRing(int, int, int, int, mg::graphics::rgba, float) override {}
    void arc(int, int, int, int, float, float, mg::graphics::rgba) override {}
    void strokeArc(int, int, int, int, float, float, mg::graphics::rgba, float) override {}
    void tri(int, int, int, int, int, int, mg::graphics::rgba) override {}
    void strokeTri(int, int, int, int, int, int, mg::graphics::rgba, float) override {}
    float getTextWidth(const char*, std::string, float, mg::graphics::FontWeight, mg::graphics::FontSlant) override { return 0.0F; }
    void drawText(const char*, int, int, std::string, float, mg::graphics::FontWeight, mg::graphics::FontSlant, mg::graphics::rgba, mg::Anchor) override {}
    mg::images::Image createNativeImage(const mg::graphics::rgba*, int, int) override { return {}; }
    void drawImage(const mg::images::Image&, int, int) override {}
    void drawImageRotated(const mg::images::Image&, int, int, float, int, int) override {}
    void drawImageScaled(const mg::images::Image&, int, int, float, float) override {}
    void drawImageTransformed(const mg::images::Image&, int, int, float, float, float, int, int) override {}
    void drawImageStretched(const mg::images::Image&, int, int, int, int) override {}
    void drawImageRegion(const mg::images::Image&, int, int, int, int, int, int, int, int) override {}
    void clip(int, int, int, int) override {}
    void clearClip() override {}
};

TEST_CASE("a face without a background clears transparently") {
    mg::gauge::GaugeFace face;
    RecordingGraphicsContext context;
    REQUIRE(context.resize(250, 240));
    mg::graphics::Graphics graphics(context);

    graphics.setFill(mg::graphics::rgba(234, 53, 31));
    face.draw(graphics);

    REQUIRE(context.clears.size() == 1);
    CHECK(context.clears[0].r == 0);
    CHECK(context.clears[0].g == 0);
    CHECK(context.clears[0].b == 0);
    CHECK(context.clears[0].a == 0);
}

TEST_CASE("image move assignment releases its previous native resource") {
    destroyedImageCount = 0;
    {
        int first = 0;
        int second = 0;
        mg::images::Image image(1, 1, &first, destroyTestImage);
        mg::images::Image replacement(2, 2, &second, destroyTestImage);

        image = std::move(replacement);

        CHECK(destroyedImageCount == 1);
        CHECK(replacement.empty());
        CHECK(image.width == 2);
        CHECK(image.height == 2);
    }
    CHECK(destroyedImageCount == 2);
}

TEST_CASE("built-in elements provide inspector layouts") {
    mg::ValueRegistry valueRegistry;
    const auto checkLayout = [&](mg::PropertyObject& object) {
        auto document = mg::json::object();
        auto writer = document.writer();
        REQUIRE(object.writeInspectorMeta(writer, &valueRegistry));
        CHECK(document.root().member("layout").isArray());
    };

    mg::gauge::FrameElement frame;
    mg::gauge::Graph graph;
    mg::gauge::Horizon horizon;
    mg::gauge::CircleElement circle;
    mg::gauge::ImageElement image;
    mg::gauge::RectangleElement rectangle;
    mg::gauge::TextElement text;
    mg::gauge::Radial radial;
    mg::graphics::Paint paint;
    mg::graphics::TextPaint textPaint;
    mg::graphics::StaticColor staticColor;
    mg::graphics::TimeColor timeColor;
    mg::graphics::UserColor userColor;
    mg::graphics::ValueColor valueColor;
    mg::graphics::ColorTimeline timeline;
    mg::graphics::PaintTimeline paintTimeline;
    mg::ValueView valueView;
    mg::gauge::RootTick rootTick;
    mg::gauge::SubTick subTick;
    mg::gauge::TickList tickList;
    checkLayout(frame);
    checkLayout(graph);
    checkLayout(horizon);
    checkLayout(circle);
    checkLayout(image);
    checkLayout(rectangle);
    checkLayout(text);
    checkLayout(radial);
    checkLayout(paint);
    checkLayout(textPaint);
    checkLayout(staticColor);
    checkLayout(timeColor);
    checkLayout(userColor);
    checkLayout(valueColor);
    checkLayout(timeline);
    checkLayout(paintTimeline);
    checkLayout(valueView);
    checkLayout(rootTick);
    checkLayout(subTick);
    checkLayout(tickList);
}

TEST_CASE("image inspector uses the asset widget") {
    mg::ValueRegistry valueRegistry;
#if MG_BUILD_EDITOR
    mg::gauge::ImageElement image;
    auto inspector = mg::json::object();
    auto inspectorWriter = inspector.writer();
    REQUIRE(image.writeInspectorMeta(inspectorWriter, &valueRegistry));

    const auto path = inspector.root().member("layout").element(0).member("children").element(0);
    std::string_view key;
    std::string_view widget;
    REQUIRE(path.member("path").read(key));
    REQUIRE(path.member("widget").read(widget));
    CHECK(key == "path");
    CHECK(widget == "asset");
#endif
}

TEST_CASE("Clay layout properties serialize grouped padding and floating placement") {
    mg::ValueRegistry valueRegistry;
    const auto source = mg::json::parse(R"({
        "width":{"mode":"percent","value":1,"limit":320},
        "height":{"mode":"grow","value":8,"limit":480},
        "direction":"vertical",
        "padding":{"left":4,"right":8,"top":12,"bottom":16},
        "childGap":6,
        "childAlignment":{"x":"center","y":"bottom"},
        "floating":{
            "mode":"relative",
            "elementAnchor":"center",
            "parentAnchor":"center",
            "offset":{"x":3,"y":-2},
            "expand":{"width":4,"height":5},
            "zIndex":7
        },
        "aspectRatio":1.25
    })");
    REQUIRE(source.valid());

    mg::gauge::Element::Layout layout;
    REQUIRE(layout.loadProperties(source.root(), &valueRegistry));
    CHECK(layout.width.mode == mg::gauge::layout::SizeMode::Percent);
    CHECK(layout.width.value == 1.0F);
    CHECK(layout.width.limit == 320.0F);
    CHECK(layout.direction == mg::gauge::layout::Direction::Vertical);
    CHECK(layout.padding.left == 4);
    CHECK(layout.padding.bottom == 16);
    CHECK(layout.childAlignment.x == mg::gauge::layout::AlignmentX::Center);
    CHECK(layout.childAlignment.y == mg::gauge::layout::AlignmentY::Bottom);
    CHECK(layout.floating.mode == mg::gauge::layout::FloatingMode::Relative);
    CHECK(layout.floating.zIndex == 7);
    CHECK(layout.aspectRatio == 1.25F);

    auto saved = mg::json::object();
    auto writer = saved.writer();
    REQUIRE(layout.saveProperties(writer, &valueRegistry));
    CHECK(saved.root().member("padding").member("left").type() == mg::json::Type::Int);
    CHECK(saved.root().member("floating").member("mode").type() == mg::json::Type::String);
    CHECK(saved.root().member("width").member("limit").type() == mg::json::Type::Number);
}

TEST_CASE("layout emits an authoritative structured inspector") {
    mg::ValueRegistry valueRegistry;
    mg::gauge::Element::Layout layout;
    auto document = mg::json::object();
    auto writer = document.writer();
    REQUIRE(layout.writeInspectorMeta(writer, &valueRegistry));

    const auto inspector = document.root();
    REQUIRE(inspector.member("properties").isArray());
    const auto presentation = inspector.member("layout");
    REQUIRE(presentation.isArray());
    REQUIRE(presentation.size() == 3);

    const auto position = presentation.element(2);
    std::string_view title;
    REQUIRE(position.member("title").read(title));
    CHECK(title == "Position");
    const auto positionNodes = position.member("children");
    REQUIRE(positionNodes.isArray());
    REQUIRE(positionNodes.size() == 5);
    const auto anchors = positionNodes.element(1);
    std::string_view widget;
    REQUIRE(anchors.member("widget").read(widget));
    CHECK(widget == "anchor-pair");
    std::string_view path;
    REQUIRE(anchors.member("bindings").member("target").read(path));
    CHECK(path == "floating.parentAnchor");
    REQUIRE(anchors.member("visibleWhen").element(0).member("path").read(path));
    CHECK(path == "floating.mode");

    const auto size = presentation.element(0);
    const auto aspectRatio = size.member("children").element(1);
    REQUIRE(aspectRatio.member("label").read(title));
    CHECK(title == "Aspect Ratio");
    REQUIRE(aspectRatio.member("widget").read(widget));
    CHECK(widget == "number");
}

TEST_CASE("layout inspector emits enum options and accepts nested property updates") {
    mg::ValueRegistry valueRegistry;
    mg::gauge::Element element{"test"};
    auto document = mg::json::object();
    auto writer = document.writer();
    REQUIRE(element.writeInspectorMeta(writer, &valueRegistry));

    const auto layout = document.root().member("properties").element(0);
    const auto width = layout.member("properties").element(0);
    const auto sizeMode = width.member("properties").element(0);
    REQUIRE(sizeMode.member("options").isArray());
    CHECK(sizeMode.member("options").size() == 4);

    const auto floating = layout.member("properties").element(6);
    const auto mode = floating.member("properties").element(0);
    REQUIRE(mode.member("options").isArray());
    CHECK(mode.member("options").size() == 3);

    mg::PropertyObject* owner = nullptr;
    const mg::Property* property = nullptr;
    REQUIRE(element.resolvePath("layout.floating.mode", owner, property));
    const auto value = mg::json::parse(R"("relative")");
    REQUIRE(owner->setProperty(property->key, value.root(), &valueRegistry));

    REQUIRE(element.resolvePath("layout.width.mode", owner, property));
    const auto fixed = mg::json::parse(R"("fixed")");
    REQUIRE(owner->setProperty(property->key, fixed.root(), &valueRegistry));
}

TEST_CASE("face inspector includes layout sections without a wrapper section") {
    mg::ValueRegistry valueRegistry;
    mg::gauge::GaugeFace face;
    mg::PropertyObject* owner = nullptr;
    const mg::Property* property = nullptr;
    REQUIRE(face.resolvePath("bgColor", owner, property));
    const auto color = mg::json::parse(R"("#336699")");
    REQUIRE(owner->setProperty(property->key, color.root(), &valueRegistry));

    auto document = mg::json::object();
    auto writer = document.writer();
    REQUIRE(face.writeInspectorMeta(writer, &valueRegistry));

    const auto inspector = document.root();
    std::string_view backgroundValue;
    REQUIRE(inspector.member("properties").element(1).member("properties").element(0).member("value").read(backgroundValue));
    CHECK(backgroundValue == "#336699FF");
    const auto presentation = inspector.member("layout");
    REQUIRE(presentation.isArray());
    REQUIRE(presentation.size() == 2);

    const auto background = presentation.element(0).member("children").element(0);
    std::string_view widget;
    REQUIRE(background.member("widget").read(widget));
    CHECK(widget == "color");

    std::string_view type;
    std::string_view path;
    REQUIRE(presentation.element(1).member("type").read(type));
    REQUIRE(presentation.element(1).member("path").read(path));
    CHECK(type == "include");
    CHECK(path == "layout");

    const auto layoutProperty = inspector.member("properties").element(0);
    REQUIRE(layoutProperty.member("layout").isArray());
    CHECK(layoutProperty.member("layout").size() == 1);
    CHECK(layoutProperty.member("properties").size() == 4);
}

TEST_CASE("floating children with grow sizing share their padded parent's bounds") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    const auto source = mg::json::parse(R"({
        "layout":{"padding":{"left":10,"right":10,"top":10,"bottom":10}},
        "children":[{
            "type":"frame",
            "layout":{"width":{"mode":"percent","value":1},"height":{"mode":"percent","value":1}},
            "children":[
                {
                    "type":"rectangle",
                    "layout":{
                        "width":{"mode":"grow"},
                        "height":{"mode":"grow"},
                        "floating":{"mode":"relative"}
                    },
                    "paint":{"fill":"#FF0000FF"},
                    "radius":8
                },
                {
                    "type":"rectangle",
                    "layout":{
                        "width":{"mode":"grow"},
                        "height":{"mode":"grow"},
                        "floating":{"mode":"relative","zIndex":1}
                    },
                    "paint":{"fill":"#00FF00FF"},
                    "radius":8
                }
            ]
        }]
    })");
    REQUIRE(source.valid());

    mg::gauge::GaugeFace face;
    REQUIRE(face.load(source.root(), &valueRegistry));
    RecordingGraphicsContext context;
    REQUIRE(context.resize(250, 240));
    mg::graphics::Graphics graphics(context);
    mg::graphics::ColorFrame colorFrame;
    mg::graphics::UserPalette palette;
    colorFrame.refresh({}, palette, valueRegistry, unitPreferences);
    graphics.beginFrame(colorFrame);
    face.layout(graphics);
    face.draw(graphics);
    graphics.endFrame();

    REQUIRE(context.roundedRects.size() == 2);
    CHECK(context.roundedRects[0].x == 10);
    CHECK(context.roundedRects[0].y == 10);
    CHECK(context.roundedRects[0].width == 230);
    CHECK(context.roundedRects[0].height == 220);
    CHECK(context.roundedRects[1].x == context.roundedRects[0].x);
    CHECK(context.roundedRects[1].y == context.roundedRects[0].y);
    CHECK(context.roundedRects[1].width == context.roundedRects[0].width);
    CHECK(context.roundedRects[1].height == context.roundedRects[0].height);
}

TEST_CASE("interleaved faces restore the previous Clay context and retain independent layout policies") {
    mg::ValueRegistry valueRegistry;
    mg::UnitPreferences unitPreferences;
    mg::test::ClayTestContext external;
    REQUIRE(external.context);
    const auto smallDocument = mg::json::parse(R"({
        "layout":{"padding":{"left":10,"right":10,"top":10,"bottom":10}},
        "children":[{"type":"rectangle","layout":{"width":{"mode":"percent","value":1},"height":{"mode":"percent","value":1}},"paint":{"fill":"#FF0000FF"},"radius":8}]
    })");
    const auto largeDocument = mg::json::parse(R"({
        "children":[{"type":"rectangle","layout":{"width":{"mode":"percent","value":1},"height":{"mode":"percent","value":1}},"paint":{"fill":"#00FF00FF"},"radius":8}]
    })");
    mg::ResourcePolicy smallPolicy;
    smallPolicy.maxElements = 8;
    mg::ResourcePolicy largePolicy;
    largePolicy.maxElements = 32;

    mg::gauge::GaugeFace small(smallPolicy);
    CHECK(Clay_GetCurrentContext() == external.context);
    REQUIRE(small.load(smallDocument.root(), &valueRegistry));

    RecordingGraphicsContext context;
    REQUIRE(context.resize(250, 240));
    mg::graphics::Graphics graphics(context);
    mg::graphics::ColorFrame colorFrame;
    mg::graphics::UserPalette palette;
    colorFrame.refresh({}, palette, valueRegistry, unitPreferences);
    graphics.beginFrame(colorFrame);
    const auto checkFace = [&](mg::gauge::GaugeFace& face, int width, int height) {
        context.roundedRects.clear();
        face.update(std::chrono::milliseconds(16), valueRegistry);
        CHECK(Clay_GetCurrentContext() == external.context);
        face.layout(graphics);
        CHECK(Clay_GetCurrentContext() == external.context);
        face.draw(graphics);
        REQUIRE(context.roundedRects.size() == 1);
        CHECK(context.roundedRects.front().width == width);
        CHECK(context.roundedRects.front().height == height);
    };
    {
        mg::gauge::GaugeFace large(largePolicy);
        CHECK(Clay_GetCurrentContext() == external.context);
        REQUIRE(large.load(largeDocument.root(), &valueRegistry));
        checkFace(small, 230, 220);
        checkFace(large, 250, 240);
        checkFace(small, 230, 220);
    }
    CHECK(Clay_GetCurrentContext() == external.context);
    CHECK(Clay_GetMaxElementCount() == 8);
    CHECK(Clay_GetMaxMeasureTextCacheWordCount() == 16);
    checkFace(small, 230, 220);
    graphics.endFrame();
}

TEST_CASE("gauge registry exposes radial element metadata") {
    const auto& registry = mg::gauge::Element::registry();
    const auto custom = registry.create("unknown-element");
    REQUIRE(custom != nullptr);
    CHECK(std::string_view(custom->typeId()) == "unknown-element");

    constexpr std::array ids{
        "frame",
        "rectangle",
        "circle",
        "text",
        "image",
        "radial",
        "graph",
        "horizon",
    };
    for (const char* id : ids) {
        const auto* descriptor = registry.find(id);
        REQUIRE(descriptor != nullptr);
        REQUIRE(descriptor->create != nullptr);
        const auto element = descriptor->create();
        CHECK(std::string_view(element->typeId()) == id);
        CHECK(element->findProperty("layout") != nullptr);
    }

    const auto graph = registry.create("graph");
    REQUIRE(graph != nullptr);
    CHECK(graph->findProperty("seconds") != nullptr);
    CHECK(graph->findProperty("value") != nullptr);

    const auto radial = registry.create("radial");
    REQUIRE(radial != nullptr);
    CHECK(radial->findProperty("parts") != nullptr);
}

TEST_CASE("gauge face round-trips radial parts") {
    mg::ValueRegistry valueRegistry;
    const auto scalePart = mg::json::parse(R"({"type":"scale","radius":0.8,"ticks":{"root":{},"subs":[]}})");
    REQUIRE(scalePart.valid());
    mg::gauge::RadialPart::OwnedPart decodedPart;
    REQUIRE(mg::decodeAny(scalePart.root(), decodedPart, &valueRegistry));
    REQUIRE(decodedPart != nullptr);
    CHECK(std::string_view(decodedPart->typeId()) == "scale");

    mg::gauge::GaugeFace source;
    const auto radial = source.createElement("radial");
    const auto parts = mg::json::parse(R"([{"type":"scale","radius":1,"ticks":{"root":{"interval":10},"subs":[]}},{"type":"needle","radius":0.75,"paint":{"fill":"#FF0000FF","thickness":2}}])");
    REQUIRE(parts.valid());
    REQUIRE(source.get(radial)->setProperty("parts", parts.root()));

    auto document = mg::json::object();
    auto writer = document.writer();
    REQUIRE(source.save(writer, &valueRegistry));
    CHECK(document.root().member("children").size() == 1);
    CHECK(document.root().member("children").element(0).member("type").type() ==
          mg::json::Type::String);
    CHECK(document.root().member("children").element(0).member("parts").size() == 2);

    mg::gauge::GaugeFace restored;
    REQUIRE(restored.load(document.root(), &valueRegistry));
    auto savedAgain = mg::json::object();
    auto savedAgainWriter = savedAgain.writer();
    REQUIRE(restored.save(savedAgainWriter, &valueRegistry));
    CHECK(savedAgain.toString() == document.toString());
}

TEST_CASE("radial parts expose embedded polymorphic collection inspector metadata") {
    mg::ValueRegistry valueRegistry;
#if MG_BUILD_EDITOR
    mg::gauge::Radial radial;
    const auto parts = mg::json::parse(
        R"([{"type":"scale","radius":1,"ticks":{"root":{},"subs":[]}},{"type":"needle","radius":0.75}])"
    );
    REQUIRE(parts.valid());
    REQUIRE(radial.setProperty("parts", parts.root(), &valueRegistry));

    auto metadata = mg::json::array();
    auto writer = metadata.writer();
    REQUIRE(radial.writePropertiesMeta(writer, &valueRegistry));

    mg::json::Reader partsMeta;
    for (std::size_t index = 0; index < metadata.root().size(); ++index) {
        const auto candidate = metadata.root().element(index);
        std::string_view key;
        if (candidate.member("key").read(key) && key == "parts") {
            partsMeta = candidate;
            break;
        }
    }
    REQUIRE(partsMeta.valid());
    CHECK(partsMeta.member("value").isArray());
    const auto collection = partsMeta.member("collection");
    REQUIRE(collection.isObject());
    REQUIRE(collection.member("types").isArray());
    CHECK(collection.member("types").size() == 2);
    REQUIRE(collection.member("items").isArray());
    CHECK(collection.member("items").size() == 2);
    REQUIRE(collection.member("operations").isArray());
    CHECK(collection.member("operations").size() == 4);

    std::string_view firstType;
    REQUIRE(collection.member("items").element(0).member("type").read(firstType));
    CHECK(firstType == "scale");
    const auto scaleInspector = collection.member("items").element(0).member("inspector");
    CHECK(scaleInspector.member("properties").isArray());
    CHECK(scaleInspector.member("layout").isArray());

    std::string_view secondType;
    REQUIRE(collection.member("items").element(1).member("type").read(secondType));
    CHECK(secondType == "needle");
    const auto needleInspector = collection.member("items").element(1).member("inspector");
    CHECK(needleInspector.member("properties").isArray());
    CHECK(needleInspector.member("layout").isArray());

    const mg::Property* partsProperty = radial.findProperty("parts");
    REQUIRE(partsProperty != nullptr);
    REQUIRE(partsProperty->meta.collection != nullptr);
    REQUIRE(partsProperty->meta.collection->mutate != nullptr);
    const auto append = mg::json::parse(R"({"action":"append","value":{"type":"scale","radius":0.5}})");
    REQUIRE(append.valid());
    REQUIRE(partsProperty->meta.collection->mutate(&radial, append.root(), &valueRegistry));
    const auto remove = mg::json::parse(R"({"action":"remove","index":2})");
    REQUIRE(remove.valid());
    REQUIRE(partsProperty->meta.collection->mutate(&radial, remove.root(), &valueRegistry));
#endif
}

TEST_CASE("radial inspector includes its non-optional ValueView fields") {
    mg::ValueRegistry valueRegistry;
#if MG_BUILD_EDITOR
    mg::gauge::Radial radial;
    auto initialMetadata = mg::json::array();
    auto initialWriter = initialMetadata.writer();
    REQUIRE(radial.writePropertiesMeta(initialWriter, &valueRegistry));

    mg::json::Reader initialValue;
    for (std::size_t index = 0; index < initialMetadata.root().size(); ++index) {
        const auto candidate = initialMetadata.root().element(index);
        std::string_view key;
        if (candidate.member("key").read(key) && key == "value") {
            initialValue = candidate;
            break;
        }
    }
    REQUIRE(initialValue.valid());
    bool nullable = false;
    REQUIRE(initialValue.member("nullable").read(nullable));
    CHECK_FALSE(nullable);
    CHECK(initialValue.member("properties").isArray());
    CHECK(initialValue.member("properties").size() == 4);

    auto inspector = mg::json::object();
    auto inspectorWriter = inspector.writer();
    REQUIRE(radial.writeInspectorMeta(inspectorWriter, &valueRegistry));
    const auto radialLayout = inspector.root().member("layout").element(0).member("children");
    REQUIRE(radialLayout.isArray());
    REQUIRE(radialLayout.size() == 2);
    std::string_view nodeType;
    std::string_view includedPath;
    REQUIRE(radialLayout.element(0).member("type").read(nodeType));
    REQUIRE(radialLayout.element(0).member("path").read(includedPath));
    CHECK(nodeType == "include");
    CHECK(includedPath == "value");
    const auto valueLayout = initialValue.member("layout");
    REQUIRE(valueLayout.isArray());
    REQUIRE(valueLayout.size() == 4);
    std::string_view selectorWidget;
    REQUIRE(valueLayout.element(0).member("widget").read(selectorWidget));
    CHECK(selectorWidget == "value-selector");

    const auto selected = mg::json::parse(R"("engineRPM")");
    REQUIRE(selected.valid());
    REQUIRE(radial.setProperty("value", selected.root(), &valueRegistry));

    auto selectedMetadata = mg::json::array();
    auto selectedWriter = selectedMetadata.writer();
    REQUIRE(radial.writePropertiesMeta(selectedWriter, &valueRegistry));
    mg::json::Reader selectedValue;
    for (std::size_t index = 0; index < selectedMetadata.root().size(); ++index) {
        const auto candidate = selectedMetadata.root().element(index);
        std::string_view key;
        if (candidate.member("key").read(key) && key == "value") {
            selectedValue = candidate;
            break;
        }
    }
    REQUIRE(selectedValue.valid());
    const auto properties = selectedValue.member("properties");
    REQUIRE(properties.isArray());
    mg::json::Reader id;
    for (std::size_t index = 0; index < properties.size(); ++index) {
        const auto candidate = properties.element(index);
        std::string_view key;
        if (candidate.member("key").read(key) && key == "id") {
            id = candidate;
            break;
        }
    }
    REQUIRE(id.valid());
    std::string_view valueId;
    REQUIRE(id.member("value").read(valueId));
    CHECK(valueId == "engineRPM");
#endif
}

TEST_CASE("value colors expose scalar and child property metadata") {
    mg::ValueRegistry valueRegistry;
#if MG_BUILD_EDITOR
    mg::graphics::ValueColor color;
    auto metadata = mg::json::array();
    auto writer = metadata.writer();
    REQUIRE(color.writePropertiesMeta(writer, &valueRegistry));

    mg::json::Reader valueMeta;
    mg::json::Reader timelineMeta;
    for (std::size_t index = 0; index < metadata.root().size(); ++index) {
        const auto candidate = metadata.root().element(index);
        std::string_view key;
        if (!candidate.member("key").read(key)) continue;
        if (key == "id") valueMeta = candidate;
        if (key == "timeline") timelineMeta = candidate;
    }

    CHECK(valueMeta.member("value").isNull());
    const auto timelineProperties = timelineMeta.member("properties");
    REQUIRE(timelineProperties.isArray());
    REQUIRE(timelineProperties.size() == 1);
    std::string_view timelineKey;
    REQUIRE(timelineProperties.element(0).member("key").read(timelineKey));
    CHECK(timelineKey == "keyframes");

    auto inspector = mg::json::object();
    auto inspectorWriter = inspector.writer();
    REQUIRE(color.writeInspectorMeta(inspectorWriter, &valueRegistry));
    const auto controls = inspector.root().member("layout").element(0).member("children");
    REQUIRE(controls.isArray());
    REQUIRE(controls.size() == 2);
    std::string_view valueWidget;
    std::string_view timelineWidget;
    REQUIRE(controls.element(0).member("widget").read(valueWidget));
    REQUIRE(controls.element(1).member("widget").read(timelineWidget));
    CHECK(valueWidget == "value-selector");
    CHECK(timelineWidget == "gradient");
#endif
}

TEST_CASE("gauge element codec owns type and property serialization") {
    mg::ValueRegistry valueRegistry;
    auto element = mg::gauge::Element::registry().create("rectangle");
    REQUIRE(element != nullptr);
    const auto radius = mg::json::parse("4.5");
    REQUIRE(radius.valid());
    REQUIRE(element->setProperty("radius", radius.root(), &valueRegistry));

    auto document = mg::json::object();
    auto writer = document.writer();
    REQUIRE(mg::encodeAny(writer, element, &valueRegistry));
    CHECK(document.root().member("type").type() == mg::json::Type::String);
    CHECK(document.root().member("radius").type() == mg::json::Type::Number);

    mg::gauge::Element::OwnedElement decoded;
    REQUIRE(mg::decodeAny(document.root(), decoded, &valueRegistry));
    REQUIRE(decoded != nullptr);
    CHECK(std::string_view(decoded->typeId()) == "rectangle");
}

TEST_CASE("gauge editor preserves hierarchy invariants through editing and history") {
    mg::ValueRegistry valueRegistry;
    mg::editor::Editor editor(valueRegistry);
    REQUIRE_FALSE(editor.exportPackage().empty());
    const mg::editor::Editor::PackageInfo packageInfo{"Package", "Author", "Description"};
    REQUIRE(editor.setPackageInfo(packageInfo));
    CHECK(editor.packageInfo().name == "Package");
    REQUIRE(editor.undo());
    CHECK(editor.packageInfo().name.empty());
    REQUIRE(editor.redo());
    CHECK(editor.packageInfo().name == "Package");

    const auto createdFace = editor.createFace("{}");
    REQUIRE(createdFace.ok);

    std::uint64_t rawFaceId = 0;
    REQUIRE(createdFace.data.root().member("id").read(rawFaceId));
    const auto faceId = static_cast<mg::editor::Editor::FaceId>(rawFaceId);
    REQUIRE(editor.setFaceName(faceId, "Main"));
    CHECK(editor.getFaceName(faceId) == "Main");

    mg::editor::ElementPlacement rootPlacement{
        faceId, mg::gauge::NodeHandle::invalid(), mg::editor::Editor::Append};
    const auto createdRoot =
        editor.createElement(rootPlacement, R"({"type":"rectangle","radius":4})");
    REQUIRE(createdRoot.ok);
    const auto root = readHandle(createdRoot.data.root().member("element"));
    REQUIRE(root.valid());

    mg::editor::ElementPlacement childPlacement{faceId, root, 0};
    const auto createdChild = editor.createElement(childPlacement, R"({"type":"circle"})");
    REQUIRE(createdChild.ok);
    const auto child = readHandle(createdChild.data.root().member("element"));
    REQUIRE(child.valid());

    auto* face = editor.getFace(faceId);
    REQUIRE(face != nullptr);
    CHECK(face->parentOf(child) == root);

    const mg::editor::ElementRef rootRef{faceId, root};
    REQUIRE(editor.setElementProperty(rootRef, "radius", "8").ok);
    const auto property = editor.getElementProperty(rootRef, "radius");
    REQUIRE(property.ok);
    double radius = 0.0;
    REQUIRE(property.data.root().member("value").read(radius));
    CHECK(radius == 8.0);

    const auto fillInspector = editor.getElementPropertyInspector(rootRef, "paint.fill");
    REQUIRE(fillInspector.ok);
    std::string_view inspectorPath;
    REQUIRE(fillInspector.data.root().member("path").read(inspectorPath));
    CHECK(inspectorPath == "paint.fill");
    std::string_view fillKey;
    REQUIRE(fillInspector.data.root().member("property").member("key").read(fillKey));
    CHECK(fillKey == "fill");
    bool fillNullable = false;
    REQUIRE(fillInspector.data.root().member("property").member("nullable").read(fillNullable));
    CHECK(fillNullable);
    CHECK_FALSE(editor.getElementPropertyInspector(rootRef, "paint.missing").ok);

    REQUIRE(editor.replaceElement(rootRef, R"({"type":"frame"})").ok);
    REQUIRE(face->get(root) != nullptr);
    CHECK(std::string_view(face->get(root)->typeId()) == "frame");
    CHECK(face->parentOf(child) == root);

    const auto hierarchy = editor.getHierarchy();
    REQUIRE(hierarchy.ok);
    CHECK(hierarchy.data.root().member("faces").size() == 1);
    CHECK(editor.listElementTypes().ok);
    const auto faceInspector = editor.getFaceInspector(faceId);
    REQUIRE(faceInspector.ok);
    CHECK(faceInspector.data.root().member("inspector").member("properties").isArray());
#if MG_BUILD_EDITOR
    CHECK(faceInspector.data.root().member("inspector").member("layout").isArray());
#endif
    const auto elementInspector = editor.getElementInspector(rootRef);
    REQUIRE(elementInspector.ok);
    CHECK(elementInspector.data.root().member("inspector").member("properties").isArray());
#if MG_BUILD_EDITOR
    CHECK(elementInspector.data.root().member("inspector").member("layout").isArray());
#endif

    const std::string package = editor.exportPackage();
    REQUIRE_FALSE(package.empty());
    const auto packageDocument = mg::json::parse(package);
    REQUIRE(packageDocument.valid());
    CHECK_FALSE(packageDocument.root().member("faces").element(0).member("id").valid());
    mg::editor::Editor restoredEditor(valueRegistry);
    REQUIRE(restoredEditor.loadPackage(package));
    CHECK(restoredEditor.faceCount() == 1);
    CHECK(restoredEditor.getHierarchy().ok);

    REQUIRE(editor.removeElement(rootRef).ok);
    CHECK(face->get(root) == nullptr);
    CHECK(face->get(child) == nullptr);
    REQUIRE(editor.undo());
    face = editor.getFace(faceId);
    REQUIRE(face != nullptr);
    CHECK(face->get(root) == nullptr);
    CHECK(editor.canRedo());
    std::size_t restoredRoots = 0;
    face->forEachRoot([&](mg::gauge::NodeHandle, const mg::gauge::Element&) { ++restoredRoots; });
    CHECK(restoredRoots == 1);
    REQUIRE(editor.redo());
    restoredRoots = 0;
    editor.getFace(faceId)->forEachRoot(
        [&](mg::gauge::NodeHandle, const mg::gauge::Element&) { ++restoredRoots; });
    CHECK(restoredRoots == 0);
}

TEST_CASE("editor batches property mutations atomically") {
    mg::ValueRegistry valueRegistry;
    mg::editor::Editor editor(valueRegistry);
    const auto createdFace = editor.createFace("{}");
    REQUIRE(createdFace.ok);
    std::uint64_t rawFaceId = 0;
    REQUIRE(createdFace.data.root().member("id").read(rawFaceId));
    const auto faceId = static_cast<mg::editor::Editor::FaceId>(rawFaceId);

    const std::vector<mg::editor::PropertyUpdate> valueColor{
        {"bgColor", R"({"type":"value"})"},
    };
    REQUIRE(editor.setFaceProperties(faceId, valueColor).ok);

    const auto createdElement = editor.createElement(
        {faceId, mg::gauge::NodeHandle::invalid(), mg::editor::Editor::Append},
        R"({"type":"rectangle","radius":8})"
    );
    REQUIRE(createdElement.ok);
    const mg::editor::ElementRef element{faceId, readHandle(createdElement.data.root().member("element"))};
    REQUIRE(element.handle.valid());

    const std::size_t historyBeforeBatch = editor.historyIndex();
    const std::vector<mg::editor::PropertyUpdate> updates{
        {"radius", "9"},
        {"paint.thickness", "3"},
    };
    REQUIRE(editor.setElementProperties(element, updates).ok);
    CHECK(editor.historyIndex() == historyBeforeBatch + 1);

    double radius = 0.0;
    const auto updatedRadius = editor.getElementProperty(element, "radius");
    REQUIRE(updatedRadius.ok);
    REQUIRE(updatedRadius.data.root().member("value").read(radius));
    CHECK(radius == 9.0);

    const std::vector<mg::editor::PropertyUpdate> invalidPath{
        {"radius", "10"},
        {"paint.missing", "4"},
    };
    CHECK_FALSE(editor.setElementProperties(element, invalidPath).ok);
    const std::vector<mg::editor::PropertyUpdate> invalidValue{
        {"radius", "10"},
        {"paint.thickness", "\"invalid\""},
    };
    CHECK_FALSE(editor.setElementProperties(element, invalidValue).ok);
    const std::vector<mg::editor::PropertyUpdate> overlappingPaths{
        {"paint", R"({"thickness":4})"},
        {"paint.thickness", "4"},
    };
    CHECK_FALSE(editor.setElementProperties(element, overlappingPaths).ok);
    CHECK(editor.historyIndex() == historyBeforeBatch + 1);

    const auto unchangedRadius = editor.getElementProperty(element, "radius");
    REQUIRE(unchangedRadius.ok);
    REQUIRE(unchangedRadius.data.root().member("value").read(radius));
    CHECK(radius == 9.0);

    REQUIRE(editor.undo());
    CHECK(editor.historyIndex() == historyBeforeBatch);
    REQUIRE(editor.redo());
    CHECK(editor.historyIndex() == historyBeforeBatch + 1);
}

TEST_CASE("editor mutates inspector collections without replacing the collection value") {
    mg::ValueRegistry valueRegistry;
    mg::editor::Editor editor(valueRegistry);
    const auto createdFace = editor.createFace("{}");
    REQUIRE(createdFace.ok);
    std::uint64_t rawFaceId = 0;
    REQUIRE(createdFace.data.root().member("id").read(rawFaceId));
    const auto faceId = static_cast<mg::editor::Editor::FaceId>(rawFaceId);

    REQUIRE(editor.setFaceProperties(faceId, {{"bgColor", R"({"type":"value"})"}}).ok);
    const auto metadata = editor.getFacePropertyInspector(faceId, "bgColor.timeline.keyframes");
    REQUIRE(metadata.ok);
    const auto collection = metadata.data.root().member("property").member("collection");
    REQUIRE(collection.isObject());
    CHECK(collection.member("default").isObject());
    CHECK(collection.member("operations").isArray());
    CHECK(collection.member("operations").size() == 4);

    const std::size_t historyBeforeAppend = editor.historyIndex();
    REQUIRE(editor.mutateFaceCollection(
        faceId, "bgColor.timeline.keyframes",
        R"({"action":"append","value":{"pos":0.25,"color":"#112233FF"}})"
    ).ok);
    CHECK(editor.historyIndex() == historyBeforeAppend + 1);

    REQUIRE(editor.mutateFaceCollection(
        faceId, "bgColor.timeline.keyframes",
        R"({"action":"append","value":{"pos":0.75,"color":"#445566FF"}})"
    ).ok);
    REQUIRE(editor.mutateFaceCollection(
        faceId, "bgColor.timeline.keyframes",
        R"({"action":"update","index":0,"updates":[{"path":"color.color","value":"#AABBCCFF"}]})"
    ).ok);
    const auto updatedKeyframes = editor.getFaceProperty(faceId, "bgColor.timeline.keyframes");
    REQUIRE(updatedKeyframes.ok);
    std::string_view updatedColor;
    REQUIRE(updatedKeyframes.data.root().member("value").element(0).member("color").read(updatedColor));
    CHECK(updatedColor == "#AABBCCFF");
    const auto itemMetadata = editor.getFaceCollectionItemInspector(faceId, "bgColor.timeline.keyframes", 1);
    REQUIRE(itemMetadata.ok);
    std::uint64_t itemIndex = 0;
    REQUIRE(itemMetadata.data.root().member("index").read(itemIndex));
    CHECK(itemIndex == 1);
    const auto itemInspector = itemMetadata.data.root().member("item").member("inspector");
    REQUIRE(itemInspector.isObject());
    CHECK(itemInspector.member("properties").isArray());
    CHECK(editor.getFaceCollectionItemInspector(faceId, "bgColor.timeline.keyframes", 2).ok);
    CHECK_FALSE(editor.getFaceCollectionItemInspector(faceId, "bgColor.timeline.keyframes", 3).ok);
    CHECK_FALSE(editor.getFaceCollectionItemInspector(faceId, "bgColor.timeline", 0).ok);
    const std::size_t historyBeforeUpdate = editor.historyIndex();
    REQUIRE(editor.mutateFaceCollection(
        faceId, "bgColor.timeline.keyframes",
        R"({"action":"update","index":0,"updates":[{"path":"pos","value":0.9}]})"
    ).ok);
    CHECK(editor.historyIndex() == historyBeforeUpdate + 1);

    const auto keyframes = editor.getFaceProperty(faceId, "bgColor.timeline.keyframes");
    REQUIRE(keyframes.ok);
    const auto values = keyframes.data.root().member("value");
    REQUIRE(values.isArray());
    REQUIRE(values.size() == 3);
    double firstPosition = 0.0;
    double secondPosition = 0.0;
    double thirdPosition = 0.0;
    REQUIRE(values.element(0).member("pos").read(firstPosition));
    REQUIRE(values.element(1).member("pos").read(secondPosition));
    REQUIRE(values.element(2).member("pos").read(thirdPosition));
    CHECK(firstPosition == doctest::Approx(0.25));
    CHECK(secondPosition == doctest::Approx(0.75));
    CHECK(thirdPosition == doctest::Approx(0.9));

    const std::size_t historyBeforeInvalid = editor.historyIndex();
    CHECK_FALSE(editor.mutateFaceCollection(
        faceId, "bgColor.timeline.keyframes",
        R"({"action":"append","value":{"pos":0.75,"color":"#FFFFFFFF"}})"
    ).ok);
    CHECK(editor.historyIndex() == historyBeforeInvalid);

    REQUIRE(editor.mutateFaceCollection(
        faceId, "bgColor.timeline.keyframes", R"({"action":"remove","index":1})"
    ).ok);
    REQUIRE(editor.undo());
    const auto restored = editor.getFaceProperty(faceId, "bgColor.timeline.keyframes");
    REQUIRE(restored.ok);
    CHECK(restored.data.root().member("value").size() == 3);
}

TEST_CASE("editor mutates collections nested in collection items") {
    mg::ValueRegistry valueRegistry;
    mg::editor::Editor editor(valueRegistry);
    const auto createdFace = editor.createFace("{}");
    REQUIRE(createdFace.ok);
    std::uint64_t rawFaceId = 0;
    REQUIRE(createdFace.data.root().member("id").read(rawFaceId));
    const auto faceId = static_cast<mg::editor::Editor::FaceId>(rawFaceId);
    const auto createdElement = editor.createElement(
        {faceId, mg::gauge::NodeHandle::invalid(), mg::editor::Editor::Append}, R"({"type":"radial"})"
    );
    REQUIRE(createdElement.ok);
    const mg::editor::ElementRef element{faceId, readHandle(createdElement.data.root().member("element"))};
    REQUIRE(editor.setElementProperty(
        element, "parts", R"([{"type":"scale","ticks":{"root":{"paint":{"fill":"#112233FF"}},"subs":[]}}])"
    ).ok);

    const std::size_t historyBeforeMutation = editor.historyIndex();
    REQUIRE(editor.mutateElementCollection(
        element, "parts",
        R"({"action":"mutate","index":0,"path":"ticks.subs","operation":{"action":"append","value":{"divisions":4}}})"
    ).ok);
    CHECK(editor.historyIndex() == historyBeforeMutation + 1);

    const auto parts = editor.getElementProperty(element, "parts");
    REQUIRE(parts.ok);
    const auto subs = parts.data.root().member("value").element(0).member("ticks").member("subs");
    REQUIRE(subs.isArray());
    REQUIRE(subs.size() == 1);
    std::int64_t divisions = 0;
    REQUIRE(subs.element(0).member("divisions").read(divisions));
    CHECK(divisions == 4);

    REQUIRE(editor.mutateElementCollection(
        element, "parts",
        R"({"action":"mutate","index":0,"path":"ticks.root.paint.fill.keyframes","operation":{"action":"update","index":0,"updates":[{"path":"color.color","value":"#AABBCCFF"}]}})"
    ).ok);
    const auto updatedParts = editor.getElementProperty(element, "parts");
    REQUIRE(updatedParts.ok);
    std::string_view updatedColor;
    REQUIRE(updatedParts.data.root().member("value").element(0).member("ticks").member("root")
        .member("paint").member("fill").member("keyframes").element(0).member("color")
        .read(updatedColor));
    CHECK(updatedColor == "#AABBCCFF");
}

TEST_CASE("editor API drives the screen-facing gauge face") {
    mg::ValueRegistry valueRegistry;
    mg::editor::Manager editors(valueRegistry);
    const auto id = editors.create();
    REQUIRE(id.valid());
    CHECK_FALSE(editors.canUndo(id));
    CHECK_FALSE(editors.canRedo(id));
    const auto values = editors.listValueIDs(id);
    REQUIRE(values.ok);
    CHECK(values.data.root().size() == valueRegistry.size());
    std::string_view secondValueId;
    REQUIRE(values.data.root().element(1).read(secondValueId));
    CHECK(secondValueId == "engineRPM");
    const auto created = editors.createFace(id, "{}");
    REQUIRE(created.ok);
    CHECK(editors.canUndo(id));
    std::uint64_t rawFaceId = 0;
    REQUIRE(created.data.root().member("id").read(rawFaceId));
    const auto faceId = static_cast<mg::editor::NodeId>(rawFaceId);
    CHECK(editors.isFace(id, faceId));
    CHECK(editors.getFace(id, faceId) != nullptr);
    CHECK(editors.getFaceInspector(id, faceId).ok);
    REQUIRE(editors.setFaceProperties(id, faceId, {{"bgColor", R"({"type":"value"})"}}).ok);
    REQUIRE(editors.mutateFaceCollection(
        id, faceId, "bgColor.timeline.keyframes",
        R"({"action":"append","value":{"pos":0.5,"color":"#112233FF"}})"
    ).ok);
    CHECK(editors.getFaceCollectionItemInspector(id, faceId, "bgColor.timeline.keyframes", 0).ok);
    CHECK(editors.exportPackage(id).ok);
    CHECK(editors.destroy(id));
}

} // namespace
