// Tests of the HD replacement of 2D images (src/engine/HDReplace.*) with synthetic images only.
#include <gtest/gtest.h>

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "engine/precomp.h"
#include "engine/FrameBuffer.h"
#include "engine/HDReplace.h"
#include "realspace/RLEShape.h"

namespace {

// Encodes a w x h picture (255 = transparent) as an RLE shape: one raw fragment per run of
// opaque pixels.
std::vector<uint8_t> encodeShape(const std::vector<uint8_t> &pix, int w, int h) {
    std::vector<uint8_t> out;
    auto put16 = [&out](int v) {
        out.push_back((uint8_t)(v & 0xFF));
        out.push_back((uint8_t)((v >> 8) & 0xFF));
    };
    put16(w - 1); // rightDist - 1
    put16(0);     // leftDist
    put16(0);     // topDist
    put16(h - 1); // botDist - 1
    for (int y = 0; y < h; y++) {
        int x = 0;
        while (x < w) {
            if (pix[y * w + x] == 255) {
                x++;
                continue;
            }
            int start = x;
            while (x < w && pix[y * w + x] != 255) x++;
            put16((x - start) << 1);
            put16(start);
            put16(y);
            for (int i = start; i < x; i++) out.push_back(pix[y * w + i]);
        }
    }
    put16(0);
    return out;
}

struct TestShape {
    std::vector<uint8_t> pix;
    std::vector<uint8_t> data;
    RLEShape shape;
    int w, h;
    TestShape(int w_, int h_, uint8_t color, bool roundCorners = false) : w(w_), h(h_) {
        pix.assign((size_t)w * h, color);
        if (roundCorners) {
            pix[0] = pix[w - 1] = pix[(h - 1) * w] = pix[h * w - 1] = 255;
        }
        // a second colour so the hash depends on content, not only on size
        pix[(h / 2) * w + w / 2] = (uint8_t)(color + 1);
        data = encodeShape(pix, w, h);
        shape.init(data.data(), data.size());
        Point2D p{0, 0};
        shape.SetPosition(&p);
    }
    void at(int x, int y) {
        Point2D p{x, y};
        shape.SetPosition(&p);
    }
};

// 256 colour palette: index i = (i, 255 - i, i / 2, 255), 255 transparent.
std::vector<uint8_t> makeLut(int shift = 0) {
    std::vector<uint8_t> lut(256 * 4);
    for (int i = 0; i < 256; i++) {
        lut[i * 4 + 0] = (uint8_t)((i + shift) & 0xFF);
        lut[i * 4 + 1] = (uint8_t)(255 - i);
        lut[i * 4 + 2] = (uint8_t)(i / 2);
        lut[i * 4 + 3] = 255;
    }
    lut[255 * 4 + 3] = 0;
    return lut;
}

HDReplace::Image solidImage(int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    HDReplace::Image img;
    img.w = w;
    img.h = h;
    img.rgba.resize((size_t)w * h * 4);
    for (size_t i = 0; i < (size_t)w * h; i++) {
        img.rgba[i * 4 + 0] = r;
        img.rgba[i * 4 + 1] = g;
        img.rgba[i * 4 + 2] = b;
        img.rgba[i * 4 + 3] = a;
    }
    return img;
}

const uint8_t *px(const std::vector<uint8_t> &canvas, int scale, int X, int Y) {
    return &canvas[((size_t)Y * 320 * scale + X) * 4];
}

class HDReplaceTest : public ::testing::Test {
protected:
    HDReplace &hd = HDReplace::instance();
    std::filesystem::path dir;
    void SetUp() override {
        hd.reset();
        dir = std::filesystem::temp_directory_path() /
              ("hdreplace_test_" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()) + "_" +
               ::testing::UnitTest::GetInstance()->current_test_info()->name());
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        hd.configure(true, dir.string(), false, (dir / "_dump").string(), 4);
    }
    void TearDown() override {
        hd.configure(false, "", false, "", 4);
        hd.reset();
        std::filesystem::remove_all(dir);
    }
};

} // namespace

TEST_F(HDReplaceTest, NameIsStableAndContentBased) {
    TestShape a(10, 8, 20), b(10, 8, 20), c(10, 8, 30);
    const uint64_t ha = HDReplace::hashPixels(a.shape.GetExpandedPixels(), 10, 8);
    EXPECT_EQ(ha, HDReplace::hashPixels(b.shape.GetExpandedPixels(), 10, 8));
    EXPECT_NE(ha, HDReplace::hashPixels(c.shape.GetExpandedPixels(), 10, 8));
    const std::string name = HDReplace::baseName(10, 8, ha);
    EXPECT_EQ(name.rfind("10x8_", 0), 0u);
    EXPECT_EQ(name.size(), std::string("10x8_").size() + 16);
}

TEST_F(HDReplaceTest, DecodedShapeMatchesSource) {
    TestShape a(12, 9, 40, true);
    ASSERT_TRUE(a.shape.uncompressed);
    ASSERT_EQ(a.shape.GetWidth(), 12);
    ASSERT_EQ(a.shape.GetHeight(), 9);
    for (int i = 0; i < 12 * 9; i++) {
        EXPECT_EQ(a.shape.GetExpandedPixels()[i], a.pix[i]) << i;
    }
}

TEST_F(HDReplaceTest, NothingToReplaceKeepsNormalPicture) {
    FrameBuffer fb(320, 200);
    fb.fillWithColor(3);
    TestShape a(16, 16, 50);
    a.at(10, 10);
    fb.drawShape(&a.shape);
    std::vector<uint8_t> canvas;
    auto lut = makeLut();
    EXPECT_FALSE(hd.compose(fb.framebuffer, 320, 200, lut.data(), canvas));
    EXPECT_TRUE(canvas.empty());
}

TEST_F(HDReplaceTest, ReplacedShapeShowsHDImageAndRestIsOriginal) {
    FrameBuffer fb(320, 200);
    fb.fillWithColor(3);
    TestShape a(16, 10, 50);
    hd.setReplacement(a.shape.GetExpandedPixels(), 16, 10, solidImage(64, 40, 1, 2, 3));
    a.at(100, 50);
    fb.drawShape(&a.shape);
    std::vector<uint8_t> canvas;
    auto lut = makeLut();
    ASSERT_TRUE(hd.compose(fb.framebuffer, 320, 200, lut.data(), canvas));
    ASSERT_EQ(canvas.size(), (size_t)1280 * 800 * 4);
    // inside the shape: the HD colour, on every sub pixel
    for (int sy = 0; sy < 4; sy++) {
        for (int sx = 0; sx < 4; sx++) {
            const uint8_t *p = px(canvas, 4, 105 * 4 + sx, 55 * 4 + sy);
            EXPECT_EQ(p[0], 1);
            EXPECT_EQ(p[1], 2);
            EXPECT_EQ(p[2], 3);
            EXPECT_EQ(p[3], 255);
        }
    }
    // outside: the original background colour, enlarged
    const uint8_t *bg = px(canvas, 4, 99 * 4 + 3, 50 * 4);
    EXPECT_EQ(bg[0], lut[3 * 4 + 0]);
    EXPECT_EQ(bg[1], lut[3 * 4 + 1]);
    EXPECT_EQ(bg[2], lut[3 * 4 + 2]);
}

TEST_F(HDReplaceTest, OverdrawnPixelsShowOriginal) {
    FrameBuffer fb(320, 200);
    fb.fillWithColor(3);
    TestShape a(20, 20, 60);
    hd.setReplacement(a.shape.GetExpandedPixels(), 20, 20, solidImage(80, 80, 9, 9, 9));
    a.at(0, 0);
    fb.drawShape(&a.shape);
    // game code draws a line and text over it, and writes the buffer directly
    fb.line(0, 5, 19, 5, 7);
    fb.framebuffer[15 * 320 + 15] = 8;
    std::vector<uint8_t> canvas;
    auto lut = makeLut();
    ASSERT_TRUE(hd.compose(fb.framebuffer, 320, 200, lut.data(), canvas));
    EXPECT_EQ(px(canvas, 4, 10 * 4, 5 * 4)[0], lut[7 * 4]);
    EXPECT_EQ(px(canvas, 4, 15 * 4, 15 * 4)[0], lut[8 * 4]);
    EXPECT_EQ(px(canvas, 4, 2 * 4, 2 * 4)[0], 9);
}

TEST_F(HDReplaceTest, SurvivesMaskedBlitThroughTemporaryBuffer) {
    // The way the cut scene player draws a layer: shape into a temporary buffer, then a
    // masked blit into the screen at an offset.
    FrameBuffer screen(320, 200);
    screen.fillWithColor(3);
    TestShape a(10, 10, 70, true);
    hd.setReplacement(a.shape.GetExpandedPixels(), 10, 10, solidImage(40, 40, 200, 100, 50));
    {
        FrameBuffer texture(320, 200);
        texture.fillWithColor(255);
        a.at(0, 0);
        texture.drawShape(&a.shape);
        screen.blitWithMask(texture.framebuffer, 30, 40, 320, 200, 255);
    }
    std::vector<uint8_t> canvas;
    auto lut = makeLut();
    ASSERT_TRUE(hd.compose(screen.framebuffer, 320, 200, lut.data(), canvas));
    EXPECT_EQ(px(canvas, 4, 35 * 4, 45 * 4)[0], 200);
    // transparent corner of the shape: background stays
    EXPECT_EQ(px(canvas, 4, 30 * 4, 40 * 4)[0], lut[3 * 4]);
    // the temporary buffer is gone, its map too: a new buffer at the same address starts clean
    FrameBuffer other(320, 200);
    other.fillWithColor(4);
    EXPECT_FALSE(hd.compose(other.framebuffer, 320, 200, lut.data(), canvas));
}

TEST_F(HDReplaceTest, ClearAndPlainBlitResetOwnership) {
    FrameBuffer fb(320, 200);
    TestShape a(8, 8, 80);
    hd.setReplacement(a.shape.GetExpandedPixels(), 8, 8, solidImage(32, 32, 1, 1, 1));
    a.at(0, 0);
    fb.drawShape(&a.shape);
    std::vector<uint8_t> canvas;
    auto lut = makeLut();
    EXPECT_TRUE(hd.compose(fb.framebuffer, 320, 200, lut.data(), canvas));
    fb.clear();
    fb.drawShape(nullptr);
    std::vector<uint8_t> same(64, 80); // same colours, but not the shape
    fb.drawShape(&a.shape);
    fb.blit(same.data(), 0, 0, 8, 8);
    EXPECT_FALSE(hd.compose(fb.framebuffer, 320, 200, lut.data(), canvas));
}

TEST_F(HDReplaceTest, ClippedShapeAtScreenEdge) {
    FrameBuffer fb(320, 200);
    fb.fillWithColor(3);
    TestShape a(20, 20, 90);
    hd.setReplacement(a.shape.GetExpandedPixels(), 20, 20, solidImage(80, 80, 33, 33, 33));
    a.at(310, 190);
    fb.drawShape(&a.shape);
    std::vector<uint8_t> canvas;
    auto lut = makeLut();
    ASSERT_TRUE(hd.compose(fb.framebuffer, 320, 200, lut.data(), canvas));
    EXPECT_EQ(px(canvas, 4, 319 * 4 + 3, 199 * 4 + 3)[0], 33);
}

TEST_F(HDReplaceTest, PartiallyTransparentHDImageBlendsOverShapeColour) {
    FrameBuffer fb(320, 200);
    fb.fillWithColor(3);
    TestShape a(4, 4, 100);
    hd.setReplacement(a.shape.GetExpandedPixels(), 4, 4, solidImage(16, 16, 0, 0, 0, 0));
    fb.drawShape(&a.shape);
    std::vector<uint8_t> canvas;
    auto lut = makeLut();
    ASSERT_TRUE(hd.compose(fb.framebuffer, 320, 200, lut.data(), canvas));
    EXPECT_EQ(px(canvas, 4, 1, 1)[0], lut[100 * 4]);
}

TEST_F(HDReplaceTest, LoadsPNGFromPackAndPrefersPaletteVariant) {
    TestShape a(6, 6, 110);
    const uint8_t *pix = a.shape.GetExpandedPixels();
    const std::string base = HDReplace::baseName(6, 6, HDReplace::hashPixels(pix, 6, 6));
    auto lutA = makeLut(0);
    auto lutB = makeLut(7);
    std::vector<uint8_t> used = {110, 111};
    char suffix[32];
    snprintf(suffix, sizeof(suffix), "_p%08x", HDReplace::paletteSignature(lutB.data(), used));
    ASSERT_TRUE(HDReplace::writePNG((dir / (base + ".png")).string(), solidImage(24, 24, 10, 0, 0)));
    ASSERT_TRUE(HDReplace::writePNG((dir / (base + suffix + ".png")).string(), solidImage(24, 24, 20, 0, 0)));

    FrameBuffer fb(320, 200);
    fb.fillWithColor(3);
    fb.drawShape(&a.shape);
    std::vector<uint8_t> canvas;
    ASSERT_TRUE(hd.compose(fb.framebuffer, 320, 200, lutA.data(), canvas));
    EXPECT_EQ(px(canvas, 4, 2, 2)[0], 10);
    ASSERT_TRUE(hd.compose(fb.framebuffer, 320, 200, lutB.data(), canvas));
    EXPECT_EQ(px(canvas, 4, 2, 2)[0], 20);
}

TEST_F(HDReplaceTest, DumpWritesEachShapeOnceWithItsPalette) {
    hd.configure(false, "", true, (dir / "_dump").string(), 4);
    TestShape a(5, 7, 120, true);
    FrameBuffer fb(320, 200);
    fb.fillWithColor(3);
    fb.drawShape(&a.shape);
    std::vector<uint8_t> canvas;
    auto lut = makeLut();
    EXPECT_FALSE(hd.compose(fb.framebuffer, 320, 200, lut.data(), canvas));
    EXPECT_FALSE(hd.compose(fb.framebuffer, 320, 200, lut.data(), canvas));
    EXPECT_EQ(hd.dumpCount(), 1u);
    const std::string base = HDReplace::baseName(5, 7, HDReplace::hashPixels(a.shape.GetExpandedPixels(), 5, 7));
    HDReplace::Image img;
    ASSERT_TRUE(HDReplace::loadPNG((dir / "_dump" / (base + ".png")).string(), img));
    ASSERT_EQ(img.w, 5);
    ASSERT_EQ(img.h, 7);
    EXPECT_EQ(img.rgba[3], 0);                  // transparent corner
    EXPECT_EQ(img.rgba[(1 * 5 + 1) * 4 + 0], lut[120 * 4 + 0]);
    EXPECT_EQ(img.rgba[(1 * 5 + 1) * 4 + 3], 255);
    // another palette: one variant file, then a cap
    for (int shift = 1; shift <= 20; shift++) {
        auto other = makeLut(shift);
        hd.compose(fb.framebuffer, 320, 200, other.data(), canvas);
    }
    EXPECT_EQ(hd.dumpCount(), 1u + 8u);
}

TEST_F(HDReplaceTest, ScalesHDImageOfAnySize) {
    // An HD image twice the size of the shape is sampled to the 4x picture.
    FrameBuffer fb(320, 200);
    TestShape a(10, 10, 130);
    HDReplace::Image img = solidImage(20, 20, 0, 0, 0);
    for (int y = 0; y < 20; y++)
        for (int x = 10; x < 20; x++) img.rgba[(y * 20 + x) * 4] = 250; // right half bright
    hd.setReplacement(a.shape.GetExpandedPixels(), 10, 10, img);
    fb.drawShape(&a.shape);
    std::vector<uint8_t> canvas;
    auto lut = makeLut();
    ASSERT_TRUE(hd.compose(fb.framebuffer, 320, 200, lut.data(), canvas));
    EXPECT_EQ(px(canvas, 4, 4, 20)[0], 0);
    EXPECT_EQ(px(canvas, 4, 36, 20)[0], 250);
    const int mid = px(canvas, 4, 20, 20)[0]; // at the edge: interpolated
    EXPECT_GT(mid, 0);
    EXPECT_LT(mid, 250);
}

TEST_F(HDReplaceTest, OffWhenNotConfigured) {
    hd.configure(false, "", false, "", 4);
    FrameBuffer fb(320, 200);
    TestShape a(8, 8, 140);
    fb.drawShape(&a.shape);
    std::vector<uint8_t> canvas;
    auto lut = makeLut();
    EXPECT_FALSE(hd.compose(fb.framebuffer, 320, 200, lut.data(), canvas));
    EXPECT_EQ(hd.shapeCount(), 0u);
}
