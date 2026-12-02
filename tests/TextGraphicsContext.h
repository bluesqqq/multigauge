#pragma once
#include <multigauge/graphics/GraphicsContext.h>
#include <cstring>
#include <vector>
class TextGraphicsContext final : public mg::graphics::GraphicsContext {
public:
    struct Draw { std::string text; int x, y; };
    std::vector<Draw> draws;
    bool record = true;
    TextGraphicsContext() { draws.reserve(64); }
    void clear(mg::graphics::rgba) override {}
    void pixel(int, int, mg::graphics::rgba) override {}
    void line(int, int, int, int, mg::graphics::rgba, float) override {}
    void rect(int, int, int, int, mg::graphics::rgba) override {}
    void strokeRect(int, int, int, int, mg::graphics::rgba, float) override {}
    void roundRect(int, int, int, int, float, mg::graphics::rgba) override {}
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
    float getTextWidth(const char* text, std::string, float pt, mg::graphics::FontWeight, mg::graphics::FontSlant) override { return float(std::strlen(text)) * pt; }
    void drawText(const char* text, int x, int y, std::string, float, mg::graphics::FontWeight, mg::graphics::FontSlant, mg::graphics::rgba, mg::Anchor) override { if (record) draws.push_back({text, x, y}); }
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
