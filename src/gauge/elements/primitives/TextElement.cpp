#include <cmath>
#include <multigauge/gauge/elements/primitives/TextElement.h>
#include <multigauge/graphics/Graphics.h>
#include <multigauge/text/EmbeddedText.h>

namespace mg::gauge {
void TextElement::draw(::mg::graphics::Graphics& g, const ::mg::Rect<float>& bounds) const {
    if (!paint_.color) return;
    g.setTextPaint(paint_);
    const auto b = bounds.toInt();
    const auto* frame = g.colorFrameToken().data();
    if (frame && frame->registry() && text_.hasEmbeds(*frame->registry())) {
        ::mg::text::TextBuffer buffer(expanded_);
        if (text_.render(buffer, *frame->registry(), frame->preferences())) {
            g.drawTextArea(expanded_, b, anchor_, useEllipses_, useHyphens_);
            return;
        }
    }
    g.drawTextArea(text_.source(), b, anchor_, useEllipses_, useHyphens_);
}
} // namespace mg::gauge
