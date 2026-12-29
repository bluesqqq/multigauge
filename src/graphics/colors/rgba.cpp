#include <multigauge/graphics/colors/rgba.h>

namespace mg::graphics {

rgba::rgba() : r(0), g(0), b(0), a(255) { }

rgba::rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) : r(r), g(g), b(b), a(a) {}

rgba::rgba(const char *s) {
    rgba newRgba;
    if (parse_hex(s, newRgba) || parse_keyword(s, newRgba)) *this = newRgba;
}

bool rgba::fromString(const char *s, rgba &out) {
    return parse_hex(s, out) || parse_keyword(s, out);
}

std::array<char, 10> rgba::toHex() const noexcept {
    constexpr char digits[] = "0123456789ABCDEF";
    const std::array channels{r, g, b, a};
    std::array<char, 10> text{'#'};
    for (std::size_t i = 0; i < channels.size(); ++i) {
        text[2 * i + 1] = digits[channels[i] >> 4];
        text[2 * i + 2] = digits[channels[i] & 0x0F];
    }
    return text;
}

void rgba::blend(const rgba &other, float t) {
    t = std::clamp(t, 0.0f, 1.0f);

    auto lerp_u8 = [&](uint8_t x, uint8_t y) -> uint8_t {
        float v = (1.0f - t) * float(x) + t * float(y);
        v = std::clamp(v, 0.0f, 255.0f);
        return (uint8_t)std::lround(v);
    };

    r = lerp_u8(r, other.r);
    g = lerp_u8(g, other.g);
    b = lerp_u8(b, other.b);
    a = lerp_u8(a, other.a);
}

rgba rgba::blended(const rgba &other, float t) const {
    t = std::clamp(t, 0.0f, 1.0f);

    auto lerp_u8 = [&](uint8_t x, uint8_t y) -> uint8_t {
        float v = (1.0f - t) * float(x) + t * float(y);
        v = std::clamp(v, 0.0f, 255.0f);
        return (uint8_t)std::lround(v);
    };

    return rgba{
        lerp_u8(r, other.r),
        lerp_u8(g, other.g),
        lerp_u8(b, other.b),
        lerp_u8(a, other.a),
    };
}

} // namespace mg::graphics
