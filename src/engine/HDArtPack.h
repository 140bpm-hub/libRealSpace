//
//  HDArtPack.h
//  libRealSpace
//
//  HD replacement pictures for the 2D cockpit art. Every bitmap drawn by the
//  HD cockpit is identified by a hash of its 320x200 pixels and its size;
//  a PNG named <hash>_<w>x<h>.png in the pack folder replaces it (any size,
//  RGBA, e.g. made with a local AI upscaler). In dump mode the original
//  pictures are written as PNG to the dump folder, ready to be upscaled.
//  The pictures come from the game data: never put them in the repository.
//
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

struct HDArtImage {
    int width{0};
    int height{0};
    std::vector<uint8_t> rgba;
};

class HDArtPack {
public:
    static HDArtPack &instance();

    bool load_enabled{true};
    bool dump_enabled{false};
    std::string dir{"./assets/hdtex/cockpit/"};
    std::string dump_dir{"./assets/hdtex/dump/"};
    // Pictures smaller than this (glyphs, cursor) are not dumped.
    int dump_min_pixels{256};

    static std::string fileName(uint64_t hash, int w, int h);
    // Replacement for a picture, nullptr if there is none (looked up once).
    const HDArtImage *find(uint64_t hash, int w, int h);
    // Writes the picture once (indices, 255 = transparent, rgbPalette = 256 x RGBA).
    void dump(uint64_t hash, int w, int h, const uint8_t *pixels, int pitch, const uint8_t *rgbaPalette);
    // Forgets what was loaded or looked up (new files are found again).
    void reset() { cache.clear(); dumped.clear(); dump_dir_ready = false; }

private:
    std::unordered_map<std::string, std::unique_ptr<HDArtImage>> cache;
    std::unordered_set<std::string> dumped;
    bool dump_dir_ready{false};
};
