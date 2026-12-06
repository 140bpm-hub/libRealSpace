#pragma once
#include "precomp.h"
#include "../realspace/RLEShape.h"


enum TextJustify {
    TEXT_JUSTIFY_LEFT = 0,
    TEXT_JUSTIFY_RIGHT = 1,
    TEXT_JUSTIFY_CENTER = 2
};

class FrameBuffer {
private:
    int textGlyphAdvance(RSFont *font, char c);

    // --- HD shadow ---------------------------------------------------------
    // Optional second buffer, hd_scale times larger, that receives every
    // drawing operation of this framebuffer at its own resolution: lines and
    // circles are drawn again with the finer grid (sharp), bitmaps (shapes,
    // glyphs, blits) are copied enlarged without filtering (same look as now).
    // The 320x200 buffer stays the reference, so all game code reading it
    // keeps working unchanged.
    FrameBuffer *hd{nullptr};
    int hd_scale{1};
    bool hd_active{false};
    uint8_t *hd_scratch{nullptr};
    int hd_scratch_size{0};
    bool hd_text_drawing{false};

    void putPixel(int x, int y, uint8_t color);
    void hdBlock(int x, int y, uint8_t color);
    void hdCopyRect(int x, int y, int w, int h, const uint8_t *src, int srcPitch, bool useMask, uint8_t mask);
    void hdLine(int x1, int y1, int x2, int y2, uint8_t color, int bx1, int bx2, int by1, int by2, int skip, int thickness);
    void hdEllipse(int x, int y, int rx, int ry, uint8_t color);
    void hdShape(RLEShape *shape, bool withBox, int bx1, int bx2, int by1, int by2);
    void hdSmoothRegion(int y0, int y1);
    bool hdScanRegion(int y0, int y1, int &minx, int &maxx, int &miny, int &maxy);
    void hdFilteredRegion(RLEShape *shape, int y0, int y1);
    // Filtered bitmaps per (shape data, position, colour offset): the cockpit
    // art is drawn every frame at the same place, the filter runs only once.
    struct HDArtEntry {
        int x0{0}, y0{0}, w{0}, h{0}; // HD rectangle
        std::vector<uint8_t> pixels;  // 255 = transparent
        std::vector<Texel> truecolor; // HD replacement colours (a = index + 1), may be empty
    };
    std::unordered_map<std::string, HDArtEntry> hd_art_cache;
    // True colour of HD replacement pictures, per HD pixel. A value is only
    // used while the HD pixel still holds the index it was written with
    // (a = index + 1), so anything drawn over it later wins.
    std::vector<Texel> hd_true;
    bool hd_true_dirty{false};
    // Nearest palette index for RGB (32x32x32 cube), built for hd_palette.
    std::vector<uint8_t> hd_quant;
    uint64_t hd_quant_key{0};
    void buildReplacement(HDArtEntry &entry, const struct HDArtImage *image, const uint8_t *orig, int origPitch, int origW, int origH);
public:
    uint8_t *framebuffer{nullptr};
    int width{0};
    int height{0};

    FrameBuffer(int w, int h);
    ~FrameBuffer();	
    void clear();
    void fillWithColor(uint8_t color);
    bool drawShape(RLEShape *shape);
    bool drawShapeWithBox(RLEShape *shape, int bx1, int bx2, int by1, int by2);
    void fillLineColor(size_t lineIndex, uint8_t color);
    void plot_pixel(int x, int y, uint8_t color);
    void line(int x1, int y1, int x2, int y2, uint8_t color);
    void lineThick(int x1, int y1, int x2, int y2, uint8_t color, int thickness);
    void lineWithSkip(int x1, int y1, int x2, int y2, uint8_t color, int skip);
    void lineWithBox(int x1, int y1, int x2, int y2, uint8_t color, int bx1, int bx2, int by1, int by2);
    void lineWithBoxWithSkip(int x1, int y1, int x2, int y2, uint8_t color, int bx1, int bx2, int by1, int by2,
                             int skip);
    void rect_slow(int left, int top, int right, int bottom, uint8_t color);
    void circle_slow(int x, int y, int radius, uint8_t color);
    void ellipse(int x, int y, int rx, int ry, uint8_t color);
    void printText(RSFont *font, Point2D *coo, char *text, uint8_t color, size_t start, uint32_t size,
                   size_t interLetterSpace, size_t spaceSize, int justify = TEXT_JUSTIFY_LEFT,
                   int zoneWidth = 320);
    void printTextFixedWidth(
        RSFont *font, Point2D coo, std::string text, uint8_t color
    );
    void printText(RSFont *font, Point2D coo, std::string text, uint8_t color);
    void printText_SM(RSFont *font, Point2D *coo, char *text, uint8_t color, size_t start, uint32_t size,
                      size_t interLetterSpace, size_t spaceSize, bool isSmall, bool fixedWidth);
    void blit(uint8_t *srcBuffer, int x, int y, int width, int height);
    void blitWithMask(uint8_t *srcBuffer, int x, int y, int width, int height, uint8_t maxk);
    void blitWithMaskAndOffset(uint8_t *srcBuffer, int x, int y, int width, int height, uint8_t maxk, uint8_t offset);
    void blitLargeBuffer(uint8_t *srcBuffer, int srcWidth, int srcHeight, int srcX, int srcY, int destX, int destY,
                         int width, int height);
    Texel* getTexture(VGAPalette* palette);
    int32_t getTextWidth(RSFont *font, std::string &text);
    int32_t getJustifiedTextWidth(RSFont *font, const std::string &text, int interLetterSpace);

    // HD shadow control. scale <= 1 turns it off (the memory is kept for reuse).
    // resync copies the current 320x200 content into the shadow when turning it
    // on; pass false when the buffer is cleared right after.
    void setHDScale(int scale, bool resync = true);
    bool hasHD() const { return hd_active && hd != nullptr; }
    int getHDScale() const { return hasHD() ? hd_scale : 1; }
    FrameBuffer *getHD() { return hasHD() ? hd : nullptr; }
    // Line thickness in HD pixels. Default (0): one logical pixel, so rows of
    // lines used as fills stay solid; the HUD uses thinner lines.
    int hd_line_thickness{0};
    // Vector look for bitmaps in the HD shadow: instead of enlarging pixel
    // blocks, the outline of the shape is interpolated (bilinear coverage,
    // threshold 1/2), so diagonals and curves of glyphs and symbols become
    // smooth while straight strokes keep their width.
    bool hd_smooth_shapes{false}; // every shape (HUD symbols and text)
    bool hd_smooth_text{false};   // only text printed with printText*
    // Art path for the other bitmaps (cockpit pictures, instruments): HD
    // replacement pictures (HDArtPack) and dump mode, else the pixel-art
    // filter (Scale2x/3x, palette exact) when hd_filter_art is set.
    bool hd_art{false};
    bool hd_filter_art{false};
    // Palette of the pictures, needed for replacements and dumps.
    const VGAPalette *hd_palette{nullptr};
    // True colours of HD replacements for the current picture, or nullptr.
    const Texel *getHDTrueColor() const { return (hasHD() && hd_true_dirty) ? hd_true.data() : nullptr; }
    // Copies only the 320x200 picture, the HD shadow is left as it is.
    void blitLogical(FrameBuffer *src, int x, int y);
    // Blits another framebuffer; uses its HD shadow when both have one.
    void blit(FrameBuffer *src, int x, int y);
    void blitWithMask(FrameBuffer *src, int x, int y, uint8_t mask);
};