#include <multigauge/graphics/Graphics.h>
#include <multigauge/gauge/elements/primitives/TextElement.h>
#include <multigauge/gauge/ticks/TickList.h>
#include <multigauge/gauge/elements/Graph.h>
#include "TextGraphicsContext.h"
#include <cstdlib>
#include <cstdio>
#include <new>

namespace { bool tracking = false; std::size_t allocations = 0; }
void* operator new(std::size_t size) {
    if (tracking) ++allocations;
    if (void* p = std::malloc(size ? size : 1)) return p;
    throw std::bad_alloc{};
}
void operator delete(void* p) noexcept { std::free(p); }
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete[](void* p) noexcept { ::operator delete(p); }
void operator delete(void* p, std::size_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t) noexcept { ::operator delete(p); }

int main() {
#if defined(_MSC_VER) && _ITERATOR_DEBUG_LEVEL > 0
    // MSVC's debug iterator proxies themselves allocate for string copies.
    // Enforce this test in Release and WASM; keep Debug functional tests active.
    return 77;
#endif
    TextGraphicsContext context;
    context.record = false;
    mg::graphics::Graphics graphics(context);
    graphics.setTextPaint(mg::graphics::rgba{255,255,255}, "sans", mg::graphics::FontWeight::Normal, mg::graphics::FontSlant::Normal, 10);
    const std::string texts[] = {"short", "A long changing label with several words and a longwordrequiringhyphenation", "line one\n\nline three"};
    mg::gauge::TextElement element;
    const auto definition = mg::json::parse(R"({"text":"Long dynamic RPM {engineRPM} and coolant {engineCoolantTemp}","paint":{"pt":10,"color":"#ffffff"},"hyphens":true})");
    if (!element.loadProperties(definition.root())) return 1;
    mg::gauge::TickList ticks;
    const auto tickDefinition = mg::json::parse(R"({"root":{"divisions":12,"paint":{"fill":"#ffffff"}},"subs":[{"divisions":4}]})");
    if (!ticks.loadProperties(tickDefinition.root())) return 1;
    mg::gauge::Graph graph;
    const auto graphDefinition = mg::json::parse(R"({"seconds":0.1,"value":"engineRPM","graphColor":"#ffffff"})");
    if (!graph.loadProperties(graphDefinition.root())) return 1;
    const auto draw = [&] {
        for (const auto& text : texts) {
            graphics.drawTextArea(text, 0, 0, 100, 80, mg::Anchor::Center, true, true);
            graphics.drawTextArea(text, 0, 0, 200, 20, mg::Anchor::BottomRight, true, false);
        }
        element.draw(graphics, {0,0,100,80});
        ticks.drawCircular(graphics, {100,100}, 80, 0, 360, 0, 100);
        graph.update(std::chrono::milliseconds(16));
        graph.draw(graphics, {0,0,100,80});
    };
    for (int i = 0; i < 20; ++i) draw();
    tracking = true;
    for (int i = 0; i < 50; ++i) draw();
    tracking = false;
    std::printf("Steady text, radial and graph allocations: %zu\n", allocations);
    return allocations == 0 ? 0 : 1;
}
