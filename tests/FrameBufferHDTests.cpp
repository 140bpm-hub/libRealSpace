#include <gtest/gtest.h>
#include "engine/precomp.h"

namespace {
void drawPattern(FrameBuffer &fb) {
    fb.clear();
    fb.line(10, 10, 140, 60, 10);
    fb.line(5, 120, 145, 100, 20);
    fb.lineWithBox(0, 0, 149, 127, 30, 20, 120, 20, 100);
    fb.lineWithSkip(75, 0, 75, 127, 40, 3);
    fb.lineWithBoxWithSkip(10, 64, 140, 64, 50, 30, 110, 0, 127, 2);
    fb.rect_slow(40, 40, 110, 90, 60);
    fb.ellipse(75, 64, 30, 20, 70);
    fb.circle_slow(75, 64, 12, 80);
    fb.plot_pixel(3, 3, 90);
    fb.lineThick(20, 110, 130, 30, 100, 3);
}
}

// The HD shadow must not change the 320x200 (logical) picture the game reads.
TEST(FrameBufferHD, LogicalPictureUnchanged) {
    FrameBuffer plain(150, 128);
    FrameBuffer hd(150, 128);
    hd.setHDScale(5, false);
    drawPattern(plain);
    drawPattern(hd);
    ASSERT_TRUE(hd.hasHD());
    EXPECT_EQ(0, memcmp(plain.framebuffer, hd.framebuffer, 150 * 128));
}

// Every HD pixel that is set must lie close to a set logical pixel (the HD
// strokes are one logical pixel wide and are clipped on the HD grid).
TEST(FrameBufferHD, ShadowMatchesLogical) {
    FrameBuffer fb(150, 128);
    fb.setHDScale(4, false);
    drawPattern(fb);
    FrameBuffer *hd = fb.getHD();
    ASSERT_NE(hd, nullptr);
    ASSERT_EQ(hd->width, 600);
    ASSERT_EQ(hd->height, 512);
    int set = 0;
    for (int y = 0; y < hd->height; y++) {
        for (int x = 0; x < hd->width; x++) {
            uint8_t v = hd->framebuffer[y * hd->width + x];
            if (v == 255) continue;
            set++;
            int lx = x / 4, ly = y / 4;
            bool isNear = false;
            for (int dy = -2; dy <= 2 && !isNear; dy++)
                for (int dx = -2; dx <= 2 && !isNear; dx++) {
                    int xx = lx + dx, yy = ly + dy;
                    if (xx < 0 || yy < 0 || xx >= fb.width || yy >= fb.height) continue;
                    isNear = fb.framebuffer[yy * fb.width + xx] != 255;
                }
            EXPECT_TRUE(isNear) << "HD pixel " << x << "," << y;
            if (!isNear) return;
        }
    }
    EXPECT_GT(set, 0);
}

// Bitmaps are enlarged block by block, and HD shadows are blitted as such.
TEST(FrameBufferHD, BlitKeepsShadow) {
    FrameBuffer hud(20, 10);
    hud.setHDScale(3, false);
    hud.clear();
    hud.line(0, 0, 19, 9, 42);
    FrameBuffer screen(320, 200);
    screen.setHDScale(3, false);
    screen.clear();
    screen.blit(&hud, 100, 50);
    FrameBuffer *a = hud.getHD();
    FrameBuffer *b = screen.getHD();
    for (int y = 0; y < a->height; y++)
        for (int x = 0; x < a->width; x++)
            ASSERT_EQ(a->framebuffer[y * a->width + x], b->framebuffer[(150 + y) * b->width + 300 + x]);

    uint8_t raw[4] = {1, 255, 3, 4};
    screen.blitWithMask(raw, 0, 0, 2, 2, 255);
    FrameBuffer *s = screen.getHD();
    EXPECT_EQ(s->framebuffer[0], 1);
    EXPECT_EQ(s->framebuffer[2 * s->width + 2], 1);
    EXPECT_EQ(s->framebuffer[3], 255);
    EXPECT_EQ(s->framebuffer[3 * s->width + 0], 3);
    EXPECT_EQ(s->framebuffer[5 * s->width + 5], 4);
}

TEST(FrameBufferHD, OffKeepsOriginalBehaviour) {
    FrameBuffer fb(32, 32);
    fb.setHDScale(4, false);
    fb.setHDScale(1);
    EXPECT_FALSE(fb.hasHD());
    EXPECT_EQ(fb.getHD(), nullptr);
    fb.clear();
    fb.line(0, 0, 31, 31, 7);
    EXPECT_EQ(fb.framebuffer[5 * 32 + 5], 7);
}

// Shapes (glyphs, symbols, cockpit art) are enlarged pixel by pixel.
TEST(FrameBufferHD, ShapeIsEnlarged) {
    // rightDist-1, leftDist, topDist, botDist-1, then fragments (code, dx, dy, texels), 0 = end.
    std::vector<uint8_t> data;
    auto s16 = [&](int16_t v) { data.push_back(v & 0xFF); data.push_back((v >> 8) & 0xFF); };
    s16(2); s16(0); s16(0); s16(1);
    s16(3 << 1); s16(0); s16(0); data.push_back(11); data.push_back(12); data.push_back(13);
    s16(2 << 1); s16(1); s16(1); data.push_back(14); data.push_back(15);
    s16(0);
    RLEShape shape;
    shape.init(data.data(), data.size());
    FrameBuffer fb(40, 30);
    fb.setHDScale(4, false);
    fb.clear();
    for (int pass = 0; pass < 2; pass++) {
        Point2D pos = {5 + pass * 20, 7 + pass * 10};
        shape.SetPosition(&pos);
        fb.drawShape(&shape);
    }
    FrameBuffer *hd = fb.getHD();
    for (int y = 0; y < hd->height; y++)
        for (int x = 0; x < hd->width; x++)
            ASSERT_EQ(hd->framebuffer[y * hd->width + x], fb.framebuffer[(y / 4) * fb.width + x / 4]) << x << "," << y;
    EXPECT_EQ(fb.framebuffer[7 * 40 + 5], 11);
    EXPECT_EQ(fb.framebuffer[18 * 40 + 27], 15);
}

// Rows of lines used as a fill stay solid in the HD shadow.
TEST(FrameBufferHD, LineFillsStaySolid) {
    FrameBuffer fb(40, 30);
    fb.setHDScale(5, false);
    fb.clear();
    for (int y = 10; y < 20; y++) fb.line(0, y, 39, y, 9);
    FrameBuffer *hd = fb.getHD();
    for (int y = 10 * 5 + 3; y < 19 * 5; y++)
        for (int x = 5; x < 35 * 5; x++)
            ASSERT_EQ(hd->framebuffer[y * hd->width + x], 9) << x << "," << y;
}

// Smooth outlines: a straight stroke keeps its width, a staircase gets smooth
// and the picture stays inside the shape's neighbourhood.
TEST(FrameBufferHD, SmoothShapes) {
    std::vector<uint8_t> data;
    auto s16 = [&](int16_t v) { data.push_back(v & 0xFF); data.push_back((v >> 8) & 0xFF); };
    // 4x4: a horizontal bar on row 0 and a diagonal staircase below.
    s16(3); s16(0); s16(0); s16(3);
    s16(4 << 1); s16(0); s16(0); for (int i = 0; i < 4; i++) data.push_back(7);
    for (int i = 1; i < 4; i++) { s16(1 << 1); s16(i); s16(i); data.push_back(7); }
    s16(0);
    RLEShape shape;
    shape.init(data.data(), data.size());
    FrameBuffer fb(20, 20);
    fb.setHDScale(8, false);
    fb.hd_smooth_shapes = true;
    fb.clear();
    Point2D pos = {5, 5};
    shape.SetPosition(&pos);
    fb.drawShape(&shape);
    FrameBuffer *hd = fb.getHD();
    auto px = [&](int x, int y) { return hd->framebuffer[y * hd->width + x]; };
    // Middle of the bar: full stroke height.
    for (int y = 5 * 8; y < 6 * 8; y++) EXPECT_EQ(px(6 * 8 + 4, y), 7) << y;
    // Centre of every staircase pixel is set.
    for (int i = 1; i < 4; i++) EXPECT_EQ(px((5 + i) * 8 + 4, (5 + i) * 8 + 4), 7);
    // Outer corner of an isolated diagonal step is cut (smoothed).
    EXPECT_EQ(px((5 + 3) * 8 + 7, (5 + 3) * 8), 255);
    // Nothing outside the shape's bounding box.
    for (int y = 0; y < hd->height; y++)
        for (int x = 0; x < hd->width; x++)
            if (x < 5 * 8 || x >= 9 * 8 || y < 5 * 8 || y >= 9 * 8) ASSERT_EQ(px(x, y), 255);
    // Logical picture unchanged.
    EXPECT_EQ(fb.framebuffer[5 * 20 + 5], 7);
    EXPECT_EQ(fb.framebuffer[8 * 20 + 8], 7);
}

// Pixel-art filter: same colours only, rounded staircase, identical on the second (cached) draw.
TEST(FrameBufferHD, ArtFilter) {
    std::vector<uint8_t> data;
    auto s16 = [&](int16_t v) { data.push_back(v & 0xFF); data.push_back((v >> 8) & 0xFF); };
    // 4x4 lower-left triangle of colour 5.
    s16(3); s16(0); s16(0); s16(3);
    for (int y = 0; y < 4; y++) { s16((y + 1) << 1); s16(0); s16(y); for (int x = 0; x <= y; x++) data.push_back(5); }
    s16(0);
    RLEShape shape;
    shape.init(data.data(), data.size());
    Point2D pos = {4, 4};
    shape.SetPosition(&pos);
    FrameBuffer fb(16, 16);
    fb.setHDScale(4, false);
    fb.hd_filter_art = true;
    fb.clear();
    fb.drawShape(&shape);
    FrameBuffer *hd = fb.getHD();
    std::vector<uint8_t> first(hd->framebuffer, hd->framebuffer + hd->width * hd->height);
    int changed = 0;
    for (int y = 0; y < hd->height; y++)
        for (int x = 0; x < hd->width; x++) {
            uint8_t v = hd->framebuffer[y * hd->width + x];
            ASSERT_TRUE(v == 5 || v == 255);
            if (v != fb.framebuffer[(y / 4) * 16 + x / 4]) changed++;
        }
    EXPECT_GT(changed, 0); // edges are no longer plain blocks
    fb.clear();
    fb.drawShape(&shape);
    EXPECT_EQ(0, memcmp(first.data(), hd->framebuffer, first.size()));
}
