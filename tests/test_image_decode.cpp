#include <doctest/doctest.h>
#include <multigauge/graphics/image/ImageDecoder.h>
#include <multigauge/io/Base64.h>

namespace {
void little(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint32_t value, int count = 4) {
    for (int i = 0; i < count; ++i) bytes[offset + i] = static_cast<std::uint8_t>(value >> (8 * i));
}
std::vector<std::uint8_t> bitmap() {
    std::vector<std::uint8_t> bytes(58);
    bytes[0] = 'B'; bytes[1] = 'M';
    little(bytes, 10, 54); little(bytes, 14, 40);
    little(bytes, 18, 1); little(bytes, 22, 1);
    little(bytes, 26, 1, 2); little(bytes, 28, 24, 2);
    bytes[54] = 96; bytes[55] = 64; bytes[56] = 32;
    return bytes;
}
}

TEST_CASE("BMP validates extent format and arithmetic before allocating pixels") {
    mg::images::ImageInfo image;
    auto bytes = bitmap();
    REQUIRE(mg::images::decodeImage(bytes.data(), bytes.size(), image, 1));
    REQUIRE(image.pixels.size() == 1);
    CHECK(image.pixels[0].r == 32);
    CHECK(image.pixels[0].g == 64);
    CHECK(image.pixels[0].b == 96);
    CHECK_FALSE(mg::images::decodeImage(bytes.data(), bytes.size(), image, 0));
    CHECK(image.pixels.empty());
    little(bytes, 18, 100000); little(bytes, 22, 100000);
    CHECK_FALSE(mg::images::decodeImage(bytes.data(), bytes.size(), image));
    CHECK(image.pixels.empty());
    little(bytes, 18, 1); little(bytes, 22, 0x80000000u);
    CHECK_FALSE(mg::images::decodeImage(bytes.data(), bytes.size(), image));
    CHECK(image.pixels.empty());
    bytes = bitmap(); little(bytes, 28, 0, 2);
    CHECK_FALSE(mg::images::decodeImage(bytes.data(), bytes.size(), image));
    bytes = bitmap(); little(bytes, 14, 0xffffffffu);
    CHECK_FALSE(mg::images::decodeImage(bytes.data(), bytes.size(), image));
    bytes = bitmap(); little(bytes, 28, 1, 2); little(bytes, 46, 0xffffffffu);
    CHECK_FALSE(mg::images::decodeImage(bytes.data(), bytes.size(), image));
    CHECK_FALSE(mg::images::decodeImage(nullptr, 100, image));
}

TEST_CASE("PNG preserves RGBA and enforces the caller budget before decoding") {
    const std::vector<unsigned char> pixels{32,64,96,0, 1,2,3,255, 4,5,6,128, 7,8,9,255};
    std::vector<unsigned char> png;
    REQUIRE(lodepng::encode(png, pixels, 2, 2) == 0);
    mg::images::ImageInfo image;
    CHECK_FALSE(mg::images::decodeImage(png.data(), png.size(), image, 3));
    CHECK(image.pixels.empty());
    REQUIRE(mg::images::decodeImage(png.data(), png.size(), image, 4));
    REQUIRE(image.pixels.size() == 4);
    CHECK(image.pixels[0].a == 0);
    CHECK(image.pixels[2].r == 4);
    CHECK(image.pixels[2].a == 128);
    // A tiny file claiming a huge valid IHDR must fail its budget before inflate.
    png[16] = png[17] = png[20] = png[21] = 0;
    png[18] = png[19] = png[22] = png[23] = 255;
    lodepng_chunk_generate_crc(png.data() + 8);
    CHECK_FALSE(mg::images::decodeImage(png.data(), png.size(), image, 512 * 1024));
    CHECK(image.pixels.empty());
}

TEST_CASE("JPEG checks decoded pixel budgets before allocating output") {
    // Embedded 2x2 solid RGB(32,64,96) baseline JPEG fixture.
    std::vector<std::uint8_t> jpeg;
    REQUIRE(mg::io::base64Decode("/9j/4AAQSkZJRgABAQEAYABgAAD/2wBDAAMCAgMCAgMDAwMEAwMEBQgFBQQEBQoHBwYIDAoMDAsKCwsNDhIQDQ4RDgsLEBYQERMUFRUVDA8XGBYUGBIUFRT/2wBDAQMEBAUEBQkFBQkUDQsNFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBT/wAARCAACAAIDASIAAhEBAxEB/8QAHwAAAQUBAQEBAQEAAAAAAAAAAAECAwQFBgcICQoL/8QAtRAAAgEDAwIEAwUFBAQAAAF9AQIDAAQRBRIhMUEGE1FhByJxFDKBkaEII0KxwRVS0fAkM2JyggkKFhcYGRolJicoKSo0NTY3ODk6Q0RFRkdISUpTVFVWV1hZWmNkZWZnaGlqc3R1dnd4eXqDhIWGh4iJipKTlJWWl5iZmqKjpKWmp6ipqrKztLW2t7i5usLDxMXGx8jJytLT1NXW19jZ2uHi4+Tl5ufo6erx8vP09fb3+Pn6/8QAHwEAAwEBAQEBAQEBAQAAAAAAAAECAwQFBgcICQoL/8QAtREAAgECBAQDBAcFBAQAAQJ3AAECAxEEBSExBhJBUQdhcRMiMoEIFEKRobHBCSMzUvAVYnLRChYkNOEl8RcYGRomJygpKjU2Nzg5OkNERUZHSElKU1RVVldYWVpjZGVmZ2hpanN0dXZ3eHl6goOEhYaHiImKkpOUlZaXmJmaoqOkpaanqKmqsrO0tba3uLm6wsPExcbHyMnK0tPU1dbX2Nna4uPk5ebn6Onq8vP09fb3+Pn6/9oADAMBAAIRAxEAPwD5Eooor7g+MP/Z", jpeg));
    mg::images::ImageInfo image;
    CHECK_FALSE(mg::images::decodeImage(jpeg.data(), jpeg.size(), image, 3));
    CHECK(image.pixels.empty());
    REQUIRE(mg::images::decodeImage(jpeg.data(), jpeg.size(), image, 4));
    CHECK(image.width == 2);
    CHECK(image.height == 2);
    REQUIRE(image.pixels.size() == 4);
    CHECK(image.pixels[0].a == 255);
}

TEST_CASE("PNG source scanline budget supports bit depths and Adam7 and rejects inflated excess") {
    const std::vector<unsigned char> pixels(17 * 13 * 4, 255);
    for (auto type : {LCT_GREY, LCT_RGB, LCT_GREY_ALPHA, LCT_RGBA}) {
        for (unsigned depth : {1u,2u,4u,8u,16u}) {
            if (type != LCT_GREY && depth < 8) continue;
            for (unsigned interlace : {0u,1u}) {
                lodepng::State state;
                state.encoder.auto_convert = 0;
                state.info_png.color.colortype = type;
                state.info_png.color.bitdepth = depth;
                state.info_png.interlace_method = interlace;
                std::vector<unsigned char> png;
                REQUIRE(lodepng::encode(png, pixels, 17, 13, state) == 0);
                mg::images::ImageInfo image;
                REQUIRE(mg::images::decodeImage(png.data(), png.size(), image, 17 * 13));
                CHECK(image.pixels.size() == 17 * 13);
            }
        }
    }
    std::vector<unsigned char> png;
    REQUIRE(lodepng::encode(png, pixels, 17, 13) == 0);
    for (int offset : {16,20}) { png[offset]=png[offset+1]=png[offset+2]=0; png[offset+3]=1; }
    lodepng_chunk_generate_crc(png.data()+8);
    mg::images::ImageInfo image;
    CHECK_FALSE(mg::images::decodeImage(png.data(), png.size(), image, 1));
    CHECK(image.pixels.empty());
}

#include "MemoryFileSystem.h"
#include "TextGraphicsContext.h"
#include <multigauge/runtime/AssetManager.h>
TEST_CASE("face image accounting charges repeated references and survives native allocation failure") {
    struct Images : TextGraphicsContext {
        int creates = 0;
        bool fail = false;
        mg::images::Image createNativeImage(const mg::graphics::rgba*, int w, int h) override {
            if (fail) {
#ifdef __EMSCRIPTEN__
                return {}; // this build preserves its existing disabled exception-catching mode
#else
                throw std::bad_alloc{};
#endif
            }
            ++creates;
            return {w,h,new int(1),[](void* p) { delete static_cast<int*>(p); }};
        }
    } context;
    mg::test::MemoryFileSystem fs;
    const auto bmp = bitmap();
    REQUIRE(fs.writeBytes("/data/packages/p/assets/images/p.bmp", bmp.data(), bmp.size()));
    mg::AssetManager assets(fs, "/data");
    mg::ResourcePolicy policy;
    policy.maxNativeImageBytes = 8;
    assets.beginFace(policy);
    mg::images::Image first, second, third;
    context.fail = true;
    CHECK_FALSE(assets.loadImage(context, "p", "p.bmp", first));
    context.fail = false;
    REQUIRE(assets.loadImage(context, "p", "p.bmp", first));
    REQUIRE(assets.loadImage(context, "p", "p.bmp", second));
    CHECK_FALSE(assets.loadImage(context, "p", "p.bmp", third));
    CHECK(context.creates == 2);
    first = {}; second = {};
    assets.beginFace(policy);
    CHECK(assets.loadImage(context, "p", "p.bmp", third));
}
