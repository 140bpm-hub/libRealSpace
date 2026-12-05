#include "HDReplace.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "../enhanced/third_party/stb_image.h"
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "third_party/stb_image_write.h"

namespace {
constexpr int kMaxVariants = 8;
constexpr uint64_t kCoordMask = 0xFFF;

inline uint64_t encodeOwner(uint32_t id, int sx, int sy) {
    return ((uint64_t)id << 24) | ((uint64_t)(sx & kCoordMask) << 12) | (uint64_t)(sy & kCoordMask);
}
inline uint32_t ownerId(uint64_t o) { return (uint32_t)(o >> 24); }
inline int ownerX(uint64_t o) { return (int)((o >> 12) & kCoordMask); }
inline int ownerY(uint64_t o) { return (int)(o & kCoordMask); }
} // namespace

HDReplace &HDReplace::instance() {
    static HDReplace inst;
    return inst;
}

void HDReplace::configure(bool replace, const std::string &packDir, bool dump, const std::string &dumpDir,
                          int scale) {
    this->replace_ = replace;
    this->dump_ = dump;
    this->pack_dir_ = packDir;
    this->dump_dir_ = dumpDir;
    this->scale_ = (std::max)(2, (std::min)(8, scale));
    if (this->dump_) {
        std::error_code ec;
        std::filesystem::create_directories(this->dump_dir_, ec);
    }
    if (this->replace_ || this->dump_) {
        printf("[hd] 2D replacement %s, dump %s, scale %d\n", replace ? packDir.c_str() : "off",
               dump ? dumpDir.c_str() : "off", this->scale_);
    }
}

void HDReplace::reset() {
    this->shapes_.clear();
    this->by_hash_.clear();
    this->images_.clear();
    this->maps_.clear();
    this->dumped_files_ = 0;
}

uint64_t HDReplace::hashPixels(const uint8_t *pix, int w, int h) {
    // FNV-1a 64 over the size and the decoded pixels: stable between runs, versions and
    // archives, the same image gets the same name wherever it is stored.
    uint64_t hsh = 0xcbf29ce484222325ull;
    auto mix = [&hsh](uint8_t b) {
        hsh ^= b;
        hsh *= 0x100000001b3ull;
    };
    mix((uint8_t)(w & 0xFF));
    mix((uint8_t)(w >> 8));
    mix((uint8_t)(h & 0xFF));
    mix((uint8_t)(h >> 8));
    const size_t n = (size_t)w * h;
    for (size_t i = 0; i < n; i++) {
        mix(pix[i]);
    }
    return hsh;
}

std::string HDReplace::baseName(int w, int h, uint64_t hash) {
    char buf[64];
    snprintf(buf, sizeof(buf), "%dx%d_%016llx", w, h, (unsigned long long)hash);
    return buf;
}

uint32_t HDReplace::paletteSignature(const uint8_t *lut, const std::vector<uint8_t> &usedIndices) {
    uint32_t hsh = 0x811c9dc5u;
    for (uint8_t idx : usedIndices) {
        for (int c = 0; c < 3; c++) {
            hsh ^= lut[idx * 4 + c];
            hsh *= 0x01000193u;
        }
    }
    return hsh;
}

bool HDReplace::loadPNG(const std::string &path, Image &img) {
    int w = 0, h = 0, n = 0;
    unsigned char *data = stbi_load(path.c_str(), &w, &h, &n, 4);
    if (data == nullptr) {
        return false;
    }
    img.w = w;
    img.h = h;
    img.rgba.assign(data, data + (size_t)w * h * 4);
    stbi_image_free(data);
    return true;
}

bool HDReplace::writePNG(const std::string &path, const Image &img) {
    if (!img.valid()) {
        return false;
    }
    return stbi_write_png(path.c_str(), img.w, img.h, 4, img.rgba.data(), img.w * 4) != 0;
}

HDReplace::Image HDReplace::shapeToImage(const uint8_t *pix, int w, int h, const uint8_t *lut) {
    Image img;
    img.w = w;
    img.h = h;
    img.rgba.assign((size_t)w * h * 4, 0);
    for (size_t i = 0; i < (size_t)w * h; i++) {
        if (pix[i] == 255) {
            continue;
        }
        const uint8_t *c = lut + pix[i] * 4;
        img.rgba[i * 4 + 0] = c[0];
        img.rgba[i * 4 + 1] = c[1];
        img.rgba[i * 4 + 2] = c[2];
        img.rgba[i * 4 + 3] = 255;
    }
    return img;
}

uint32_t HDReplace::shapeId(const uint8_t *pix, int w, int h) {
    const uint64_t hsh = hashPixels(pix, w, h);
    auto it = this->by_hash_.find(hsh);
    if (it != this->by_hash_.end()) {
        return it->second;
    }
    if (this->shapes_.size() >= 0xFFFFFFF0u) {
        return 0;
    }
    Shape s;
    s.hash = hsh;
    s.w = w;
    s.h = h;
    s.pix.assign(pix, pix + (size_t)w * h);
    bool used[256] = {false};
    for (uint8_t v : s.pix) {
        used[v] = true;
    }
    for (int i = 0; i < 255; i++) {
        if (used[i]) {
            s.used.push_back((uint8_t)i);
        }
    }
    this->shapes_.push_back(std::move(s));
    const uint32_t id = (uint32_t)this->shapes_.size();
    this->by_hash_[hsh] = id;
    return id;
}

HDReplace::OwnerMap *HDReplace::mapFor(const uint8_t *buf, int w, int h, bool create) {
    auto it = this->maps_.find(buf);
    if (it != this->maps_.end()) {
        if (it->second.w == w && it->second.h == h) {
            return &it->second;
        }
        if (!create) {
            return nullptr; // read with another layout: not usable
        }
        // Same address, other buffer (freed without release): start again.
        this->maps_.erase(it);
    }
    if (!create) {
        return nullptr;
    }
    OwnerMap &m = this->maps_[buf];
    m.w = w;
    m.h = h;
    m.owner.assign((size_t)w * h, 0);
    m.any = false;
    return &m;
}

void HDReplace::onShapeDrawn(const uint8_t *dst, int dstW, int dstH, const uint8_t *pix, int w, int h, int px,
                             int py, int cx1, int cx2, int cy1, int cy2) {
    if (!this->tracking() || dst == nullptr || pix == nullptr || w <= 0 || h <= 0 || w > 4095 || h > 4095) {
        return;
    }
    const uint32_t id = this->shapeId(pix, w, h);
    if (id == 0) {
        return;
    }
    OwnerMap *m = this->mapFor(dst, dstW, dstH, true);
    const int x0 = (std::max)({0, cx1, px});
    const int x1 = (std::min)({dstW - 1, cx2, px + w - 1});
    const int y0 = (std::max)({0, cy1, py});
    const int y1 = (std::min)({dstH - 1, cy2, py + h - 1});
    for (int y = y0; y <= y1; y++) {
        const int sy = y - py;
        const uint8_t *srow = pix + (size_t)sy * w;
        const uint8_t *drow = dst + (size_t)y * dstW;
        uint64_t *orow = m->owner.data() + (size_t)y * dstW;
        for (int x = x0; x <= x1; x++) {
            const int sx = x - px;
            const uint8_t v = srow[sx];
            // Transparent pixels were not written; a pixel that does not hold the shape's
            // colour was not written either (colour offset, clipping we did not see).
            if (v == 255 || drow[x] != v) {
                continue;
            }
            orow[x] = encodeOwner(id, sx, sy);
            m->any = true;
        }
    }
}

void HDReplace::onBlit(const uint8_t *dst, int dstW, int dstH, const uint8_t *src, int srcW, int srcH, int srcX,
                       int srcY, int dstX, int dstY, int w, int h, int mask) {
    if (!this->tracking() || dst == nullptr || src == nullptr) {
        return;
    }
    OwnerMap *sm = this->mapFor(src, srcW, srcH, false);
    OwnerMap *dm = this->mapFor(dst, dstW, dstH, false);
    if (sm == nullptr && dm == nullptr) {
        return;
    }
    if (dm == nullptr) {
        dm = this->mapFor(dst, dstW, dstH, true);
        sm = this->mapFor(src, srcW, srcH, false); // the map table may have moved
    }
    const int cs = (std::max)({0, -srcX, -dstX});
    const int ce = (std::min)({w, srcW - srcX, dstW - dstX});
    const int rs = (std::max)({0, -srcY, -dstY});
    const int re = (std::min)({h, srcH - srcY, dstH - dstY});
    if (ce <= cs || re <= rs) {
        return;
    }
    for (int r = rs; r < re; r++) {
        const size_t so = (size_t)(srcY + r) * srcW + srcX;
        const size_t d0 = (size_t)(dstY + r) * dstW + dstX;
        for (int c = cs; c < ce; c++) {
            const uint8_t v = src[so + c];
            if (mask >= 0 && v == (uint8_t)mask) {
                continue;
            }
            const uint64_t o = (sm != nullptr) ? sm->owner[so + c] : 0;
            dm->owner[d0 + c] = o;
            if (o != 0) {
                dm->any = true;
            }
        }
    }
}

void HDReplace::onClear(const uint8_t *buf) {
    auto it = this->maps_.find(buf);
    if (it == this->maps_.end() || !it->second.any) {
        return;
    }
    std::fill(it->second.owner.begin(), it->second.owner.end(), 0);
    it->second.any = false;
}

void HDReplace::onRelease(const uint8_t *buf) { this->maps_.erase(buf); }

void HDReplace::setReplacement(const uint8_t *pix, int w, int h, const Image &img) {
    const uint32_t id = this->shapeId(pix, w, h);
    if (id == 0) {
        return;
    }
    this->images_.push_back(img);
    this->shapes_[id - 1].base = (int)this->images_.size() - 1;
    this->shapes_[id - 1].bySig.clear();
}

int HDReplace::replacementFor(Shape &s, uint32_t sig) {
    auto it = s.bySig.find(sig);
    if (it != s.bySig.end()) {
        return it->second;
    }
    int result = -1;
    if (!this->pack_dir_.empty()) {
        char suffix[32];
        snprintf(suffix, sizeof(suffix), "_p%08x", sig);
        Image img;
        const std::string name = baseName(s.w, s.h, s.hash);
        if (loadPNG(this->pack_dir_ + "/" + name + suffix + ".png", img) && img.valid()) {
            this->images_.push_back(std::move(img));
            result = (int)this->images_.size() - 1;
        }
    }
    if (result < 0) {
        if (s.base == -2) {
            s.base = -1;
            Image img;
            if (!this->pack_dir_.empty() &&
                loadPNG(this->pack_dir_ + "/" + baseName(s.w, s.h, s.hash) + ".png", img) && img.valid()) {
                this->images_.push_back(std::move(img));
                s.base = (int)this->images_.size() - 1;
            }
        }
        result = s.base;
    }
    s.bySig[sig] = result;
    return result;
}

void HDReplace::dumpShape(Shape &s, const uint8_t *lut, uint32_t sig) {
    std::string name = baseName(s.w, s.h, s.hash);
    if (s.dumpedBase) {
        if (s.dumpedSigs.count(sig) != 0 || (int)s.dumpedSigs.size() > kMaxVariants) {
            return;
        }
        char suffix[32];
        snprintf(suffix, sizeof(suffix), "_p%08x", sig);
        name += suffix;
    }
    s.dumpedBase = true;
    s.dumpedSigs.insert(sig);
    const std::string path = this->dump_dir_ + "/" + name + ".png";
    if (std::filesystem::exists(path)) {
        return;
    }
    if (writePNG(path, shapeToImage(s.pix.data(), s.w, s.h, lut))) {
        this->dumped_files_++;
    }
}

bool HDReplace::compose(const uint8_t *fb, int w, int h, const uint8_t *lut, std::vector<uint8_t> &out) {
    if (!this->tracking()) {
        return false;
    }
    OwnerMap *m = this->mapFor(fb, w, h, false);
    if (m == nullptr || !m->any) {
        return false;
    }
    // Pass 1: which pixels on screen still show a shape, and which of those have an HD image.
    const size_t n = (size_t)w * h;
    std::vector<int> img_of(n, -1);
    std::unordered_map<uint32_t, int> frame_image; // shape id -> image index this frame
    bool any = false;
    for (size_t i = 0; i < n; i++) {
        const uint64_t o = m->owner[i];
        if (o == 0) {
            continue;
        }
        const uint32_t id = ownerId(o);
        if (id == 0 || id > this->shapes_.size()) {
            continue;
        }
        Shape &s = this->shapes_[id - 1];
        const int sx = ownerX(o), sy = ownerY(o);
        if (sx >= s.w || sy >= s.h || s.pix[(size_t)sy * s.w + sx] != fb[i]) {
            continue; // overwritten since
        }
        auto fit = frame_image.find(id);
        int img = -1;
        if (fit == frame_image.end()) {
            const uint32_t sig = paletteSignature(lut, s.used);
            if (this->dump_) {
                this->dumpShape(s, lut, sig);
            }
            img = this->replace_ ? this->replacementFor(s, sig) : -1;
            frame_image[id] = img;
        } else {
            img = fit->second;
        }
        if (img >= 0) {
            img_of[i] = img;
            any = true;
        }
    }
    if (!any) {
        return false;
    }
    // Pass 2: build the picture.
    const int S = this->scale_;
    const int W = w * S;
    out.resize((size_t)W * h * S * 4);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const size_t i = (size_t)y * w + x;
            const uint8_t *base = lut + fb[i] * 4;
            const int img = img_of[i];
            if (img < 0) {
                for (int j = 0; j < S; j++) {
                    uint8_t *o = &out[(((size_t)(y * S + j)) * W + (size_t)x * S) * 4];
                    for (int k = 0; k < S; k++) {
                        memcpy(o + k * 4, base, 4);
                    }
                }
                continue;
            }
            const Image &im = this->images_[img];
            const uint64_t ow = m->owner[i];
            const Shape &s = this->shapes_[ownerId(ow) - 1];
            const int sx = ownerX(ow), sy = ownerY(ow);
            const float fx = (float)im.w / (float)(s.w * S);
            const float fy = (float)im.h / (float)(s.h * S);
            for (int j = 0; j < S; j++) {
                const float v = ((float)(sy * S + j) + 0.5f) * fy - 0.5f;
                int y0 = (int)floorf(v);
                const float ty = v - (float)y0;
                int y1 = (std::min)(im.h - 1, (std::max)(0, y0 + 1));
                y0 = (std::min)(im.h - 1, (std::max)(0, y0));
                uint8_t *o = &out[(((size_t)(y * S + j)) * W + (size_t)x * S) * 4];
                for (int k = 0; k < S; k++) {
                    const float u = ((float)(sx * S + k) + 0.5f) * fx - 0.5f;
                    int x0 = (int)floorf(u);
                    const float tx = u - (float)x0;
                    int x1 = (std::min)(im.w - 1, (std::max)(0, x0 + 1));
                    x0 = (std::min)(im.w - 1, (std::max)(0, x0));
                    const uint8_t *p00 = &im.rgba[((size_t)y0 * im.w + x0) * 4];
                    const uint8_t *p10 = &im.rgba[((size_t)y0 * im.w + x1) * 4];
                    const uint8_t *p01 = &im.rgba[((size_t)y1 * im.w + x0) * 4];
                    const uint8_t *p11 = &im.rgba[((size_t)y1 * im.w + x1) * 4];
                    const float w00 = (1 - tx) * (1 - ty), w10 = tx * (1 - ty), w01 = (1 - tx) * ty, w11 = tx * ty;
                    // premultiplied bilinear sample
                    const float a = (p00[3] * w00 + p10[3] * w10 + p01[3] * w01 + p11[3] * w11) / 255.0f;
                    for (int c = 0; c < 3; c++) {
                        const float pc = (p00[c] * p00[3] * w00 + p10[c] * p10[3] * w10 + p01[c] * p01[3] * w01 +
                                          p11[c] * p11[3] * w11) /
                                         255.0f;
                        const float r = pc + base[c] * (1.0f - a);
                        o[k * 4 + c] = (uint8_t)(std::min)(255.0f, r + 0.5f);
                    }
                    o[k * 4 + 3] = base[3];
                }
            }
        }
    }
    return true;
}
