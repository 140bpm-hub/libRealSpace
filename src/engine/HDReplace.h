#pragma once
//
// HDReplace: optional high resolution replacement of 2D images.
//
// Every RLE shape (backgrounds, figures, faces, sprites, menu art, glyphs) drawn into a
// FrameBuffer is identified by a hash of its decoded 8-bit pixels. With a pack of PNG files
// (assets/hdpack/WxH_HASH.png) the final 320x200 picture is rebuilt at a higher resolution:
// where a pixel on screen still comes from a shape that has a replacement, the HD image is
// shown, everywhere else the original pixel (enlarged).
//
// How the origin of a pixel is tracked: each tracked buffer gets an "owner map" next to it
// (one 64 bit entry per pixel = shape id + position inside the shape). drawShape writes it,
// blits copy it, clear() resets it. Any other write (lines, text, direct memcpy by game code)
// is caught at compose time: an owner entry is only used if the pixel on screen still has
// the colour index the shape has at that position. So stale entries can never show a wrong
// HD picture, at worst the original pixel is shown.
//
// Dump mode writes every shape the first time it is shown, with the palette it is shown
// with, as WxH_HASH.png (original size, RGBA, transparent background). A second palette for
// the same shape gives WxH_HASH_pSIG.png (at most 8 variants per shape).
//
// The class has no OpenGL and no FrameBuffer dependency, so it can be unit tested alone.
//
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class HDReplace {
public:
    struct Image {
        int w{0};
        int h{0};
        std::vector<uint8_t> rgba; // w * h * 4, straight alpha
        bool valid() const { return w > 0 && h > 0 && rgba.size() == (size_t)w * h * 4; }
    };

    static HDReplace &instance();

    // replace: use the PNG files of packDir. dump: write the shapes shown into dumpDir.
    // scale: size of the composed picture = 320x200 * scale (2..8).
    void configure(bool replace, const std::string &packDir, bool dump, const std::string &dumpDir, int scale);
    // Something to do at all? FrameBuffer hooks return at once when false.
    bool tracking() const { return replace_ || dump_; }
    bool replacing() const { return replace_; }
    int scale() const { return scale_; }

    // --- hooks for FrameBuffer -------------------------------------------------------------
    // A shape (decoded pixels pix, w x h, 255 = transparent) was drawn with its top left corner
    // at px, py into dst (dstW x dstH). Only destination pixels inside [cx1, cx2] x [cy1, cy2]
    // (inclusive, screen coordinates) were written.
    void onShapeDrawn(const uint8_t *dst, int dstW, int dstH, const uint8_t *pix, int w, int h, int px, int py,
                      int cx1, int cx2, int cy1, int cy2);
    // A rectangle (w x h) of src (srcW wide) starting at srcX, srcY was copied to dst at dstX, dstY.
    // mask >= 0: source pixels with that index were not copied. Clipping as in FrameBuffer.
    void onBlit(const uint8_t *dst, int dstW, int dstH, const uint8_t *src, int srcW, int srcH, int srcX, int srcY,
                int dstX, int dstY, int w, int h, int mask);
    // The whole buffer was overwritten with one colour.
    void onClear(const uint8_t *buf);
    // The buffer is freed.
    void onRelease(const uint8_t *buf);

    // --- composing -----------------------------------------------------------------------
    // Builds the HD picture of fb (w x h indexed, normally 320x200) into out (w*scale x
    // h*scale, RGBA, same layout as Texel). lut = 256 RGBA colours of the current palette.
    // Returns false, and leaves out alone, when no visible pixel has a replacement (the
    // caller shows the normal picture then). Also performs the dump.
    bool compose(const uint8_t *fb, int w, int h, const uint8_t *lut, std::vector<uint8_t> &out);

    // --- names and helpers ---------------------------------------------------------------
    static uint64_t hashPixels(const uint8_t *pix, int w, int h);
    // "WxH_0123456789abcdef"
    static std::string baseName(int w, int h, uint64_t hash);
    // Signature of the colours a shape uses in a palette (for palette variants).
    static uint32_t paletteSignature(const uint8_t *lut, const std::vector<uint8_t> &usedIndices);
    static bool loadPNG(const std::string &path, Image &img);
    static bool writePNG(const std::string &path, const Image &img);
    // RGBA picture of the shape in the palette lut, index 255 transparent.
    static Image shapeToImage(const uint8_t *pix, int w, int h, const uint8_t *lut);

    // For tests: set the replacement of a shape directly instead of loading it from disk.
    void setReplacement(const uint8_t *pix, int w, int h, const Image &img);
    // Number of shapes seen, files written by the dump.
    size_t shapeCount() const { return shapes_.size(); }
    size_t dumpCount() const { return dumped_files_; }
    // Forget everything (shapes, owner maps, cached images).
    void reset();

private:
    struct Shape {
        uint64_t hash{0};
        int w{0};
        int h{0};
        std::vector<uint8_t> pix;
        std::vector<uint8_t> used; // colour indices used
        // replacement per palette signature: index into images_, -1 = none
        std::unordered_map<uint32_t, int> bySig;
        int base{-2}; // -2 = not looked up yet, -1 = none
        std::unordered_set<uint32_t> dumpedSigs;
        bool dumpedBase{false};
    };
    struct OwnerMap {
        int w{0};
        int h{0};
        std::vector<uint64_t> owner; // 0 = none, else (id << 24) | (sx << 12) | sy
        bool any{false};
    };

    bool replace_{false};
    bool dump_{false};
    int scale_{4};
    std::string pack_dir_;
    std::string dump_dir_;
    size_t dumped_files_{0};

    std::vector<Shape> shapes_; // id = index + 1
    std::unordered_map<uint64_t, uint32_t> by_hash_;
    std::vector<Image> images_;
    std::unordered_map<const uint8_t *, OwnerMap> maps_;

    uint32_t shapeId(const uint8_t *pix, int w, int h);
    OwnerMap *mapFor(const uint8_t *buf, int w, int h, bool create);
    int replacementFor(Shape &s, uint32_t sig);
    void dumpShape(Shape &s, const uint8_t *lut, uint32_t sig);
};
