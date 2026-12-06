//
//  HDArtPack.cpp
//  libRealSpace
//
#include "HDArtPack.h"
#include <cstdio>
#include <filesystem>

// Static copies of stb, so they do not clash with the one of the enhanced library.
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "../enhanced/third_party/stb_image.h"
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../enhanced/third_party/stb_image_write.h"

HDArtPack &HDArtPack::instance() {
    static HDArtPack pack;
    return pack;
}

std::string HDArtPack::fileName(uint64_t hash, int w, int h) {
    char buf[64];
    snprintf(buf, sizeof(buf), "%016llx_%dx%d.png", (unsigned long long)hash, w, h);
    return buf;
}

const HDArtImage *HDArtPack::find(uint64_t hash, int w, int h) {
    const std::string name = fileName(hash, w, h);
    auto it = this->cache.find(name);
    if (it != this->cache.end()) {
        return it->second.get();
    }
    std::unique_ptr<HDArtImage> image;
    const std::string path = this->dir + name;
    std::error_code ec;
    if (std::filesystem::exists(path, ec)) {
        int iw = 0, ih = 0, comp = 0;
        unsigned char *pixels = stbi_load(path.c_str(), &iw, &ih, &comp, 4);
        if (pixels != nullptr && iw > 0 && ih > 0) {
            image = std::make_unique<HDArtImage>();
            image->width = iw;
            image->height = ih;
            image->rgba.assign(pixels, pixels + (size_t)iw * ih * 4);
            printf("[hdart] %s -> %dx%d\n", name.c_str(), iw, ih);
        } else {
            printf("[hdart] could not load %s\n", path.c_str());
        }
        if (pixels != nullptr) {
            stbi_image_free(pixels);
        }
    }
    const HDArtImage *result = image.get();
    this->cache.emplace(name, std::move(image));
    return result;
}

void HDArtPack::dump(uint64_t hash, int w, int h, const uint8_t *pixels, int pitch, const uint8_t *rgbaPalette) {
    if (w * h < this->dump_min_pixels) {
        return;
    }
    const std::string name = fileName(hash, w, h);
    if (!this->dumped.insert(name).second) {
        return;
    }
    std::error_code ec;
    if (!this->dump_dir_ready) {
        std::filesystem::create_directories(this->dump_dir, ec);
        this->dump_dir_ready = true;
    }
    const std::string path = this->dump_dir + name;
    if (std::filesystem::exists(path, ec)) {
        return;
    }
    std::vector<uint8_t> rgba((size_t)w * h * 4);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint8_t v = pixels[(size_t)y * pitch + x];
            uint8_t *o = &rgba[((size_t)y * w + x) * 4];
            if (v == 255) {
                o[0] = o[1] = o[2] = o[3] = 0;
            } else {
                o[0] = rgbaPalette[v * 4 + 0];
                o[1] = rgbaPalette[v * 4 + 1];
                o[2] = rgbaPalette[v * 4 + 2];
                o[3] = 255;
            }
        }
    }
    // Spread the edge colours into the transparent pixels (alpha stays 0),
    // so upscalers do not pull black into the outline.
    std::vector<uint8_t> filled(rgba.size());
    for (int pass = 0; pass < 4; pass++) {
        filled = rgba;
        bool changed = false;
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                uint8_t *o = &filled[((size_t)y * w + x) * 4];
                if (rgba[((size_t)y * w + x) * 4 + 3] != 0 || o[0] || o[1] || o[2]) continue;
                int sum[3] = {0, 0, 0}, n = 0;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        int xx = x + dx, yy = y + dy;
                        if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
                        const uint8_t *q = &rgba[((size_t)yy * w + xx) * 4];
                        if (q[3] == 0 && !q[0] && !q[1] && !q[2]) continue;
                        sum[0] += q[0]; sum[1] += q[1]; sum[2] += q[2]; n++;
                    }
                if (n > 0) {
                    o[0] = (uint8_t)(sum[0] / n); o[1] = (uint8_t)(sum[1] / n); o[2] = (uint8_t)(sum[2] / n);
                    changed = true;
                }
            }
        }
        rgba.swap(filled);
        if (!changed) break;
    }
    if (stbi_write_png(path.c_str(), w, h, 4, rgba.data(), w * 4)) {
        printf("[hdart] dumped %s\n", name.c_str());
    }
}
