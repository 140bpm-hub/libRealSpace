#include "../strike_commander/precomp.h"
#include "EnhancedCockpit.h"
#include <cstdio>
#include <filesystem>
#include <string>
#include "../engine/Config.hpp"
#include "../engine/SCRenderer.h"
#include "../engine/Texture.h"
#include "../realspace/RSEntity.h"
#include "../realspace/RSImage.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "third_party/stb_image.h"
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "third_party/stb_image_write.h"

static const char *HD_DIR = "./assets/hdtex/";

void EnhancedCockpit::init() {
    SCCockpit::init();
    if (Config::getInstance().getBool("Video", "hd_textures_dump", false)) {
        const int dumped = this->dumpTextures();
        printf("[enhanced] HD textures: %d cockpit images dumped to %sdump3d/\n", dumped, HD_DIR);
    }
    if (!Config::getInstance().getBool("Video", "hd_textures", false)) {
        return;
    }
    const int replaced = this->replaceTextures();
    printf("[enhanced] HD textures: %d replaced (%s)\n", replaced, HD_DIR);
}

int EnhancedCockpit::replaceTextures() {
    if (this->cockpit == nullptr || this->cockpit->REAL.OBJS == nullptr) {
        return 0;
    }
    int replaced = 0;
    for (RSImage *image : this->cockpit->REAL.OBJS->images) {
        if (image != nullptr && this->uploadReplacement(image)) {
            replaced++;
        }
    }
    return replaced;
}

std::string EnhancedCockpit::fileName(RSImage *image) {
    char name[9] = {0};
    for (int i = 0; i < 8; i++) {
        const char c = image->name[i];
        if (c == 0) {
            break;
        }
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
        name[i] = ok ? c : '_';
    }
    if (name[0] == 0) {
        return "";
    }
    return std::string(name) + "_" + std::to_string(image->width) + "x" + std::to_string(image->height) + ".png";
}

int EnhancedCockpit::dumpTextures() {
    if (this->cockpit == nullptr || this->cockpit->REAL.OBJS == nullptr) {
        return 0;
    }
    const std::string dir = std::string(HD_DIR) + "dump3d/";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    int dumped = 0;
    for (RSImage *image : this->cockpit->REAL.OBJS->images) {
        if (image == nullptr || image->data == nullptr || image->width == 0 || image->height == 0) {
            continue;
        }
        const std::string name = fileName(image);
        if (name.empty()) {
            continue;
        }
        VGAPalette *palette = image->palette != nullptr ? image->palette : &this->palette;
        const int w = (int)image->width, h = (int)image->height;
        std::vector<uint8_t> rgba((size_t)w * h * 4);
        for (int i = 0; i < w * h; i++) {
            const Texel *t = palette->GetRGBColor(image->data[i]);
            rgba[i * 4 + 0] = t->r;
            rgba[i * 4 + 1] = t->g;
            rgba[i * 4 + 2] = t->b;
            rgba[i * 4 + 3] = t->a;
        }
        if (stbi_write_png((dir + name).c_str(), w, h, 4, rgba.data(), w * 4)) {
            dumped++;
        }
    }
    return dumped;
}

bool EnhancedCockpit::uploadReplacement(RSImage *image) {
    char name[9] = {0};
    for (int i = 0; i < 8; i++) {
        const char c = image->name[i];
        if (c == 0) {
            break;
        }
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
        name[i] = ok ? c : '_';
    }
    if (name[0] == 0) {
        return false;
    }
    const std::string path = std::string(HD_DIR) + name + "_" + std::to_string(image->width) + "x" +
                             std::to_string(image->height) + ".png";
    if (!std::filesystem::exists(path)) {
        return false;
    }
    int w = 0;
    int h = 0;
    int comp = 0;
    unsigned char *pixels = stbi_load(path.c_str(), &w, &h, &comp, 4);
    if (pixels == nullptr || w <= 0 || h <= 0) {
        printf("[enhanced] HD textures: could not load %s\n", path.c_str());
        if (pixels != nullptr) {
            stbi_image_free(pixels);
        }
        return false;
    }
    Texture *texture = image->GetTexture();
    glBindTexture(GL_TEXTURE_2D, texture->id);
    glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    stbi_image_free(pixels);
    printf("[enhanced] HD textures: %s -> %dx%d\n", path.c_str(), w, h);
    return true;
}
