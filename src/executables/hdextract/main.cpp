//
//  hdextract: exports the images of the game archives as PNG files named the way the HD
//  replacement looks for them (WxH_HASH.png, see src/engine/HDReplace.h).
//
//  hdextract [SC.DAT] [output folder]
//      SC.DAT         CD image of the game (default ./SC.DAT)
//      output folder  default ./assets/hdpack/_extract
//
//  Every .PAK and .SHP archive in the TRE files is opened; every entry that is a set of RLE
//  images is decoded. Each distinct image is written once, into a folder per archive, in the
//  default game palette (colours of scenes with their own palette can be off; the dump mode
//  of the game, NEOSC_HD_DUMP=1, writes them with the palette actually used). The name only
//  depends on the pixels, so it matches the dump and the game whatever the colours.
//  index.csv lists archive, entry, image and name of every image found.
//
//  The files are made from your own copy of the game: keep them on your computer.
//
#include "../../strike_commander/precomp.h"
#include "../../engine/HDReplace.h"

#include <filesystem>
#include <fstream>
#include <unordered_set>

namespace {

uint32_t readLE32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

std::string upper(std::string s) {
    for (char &c : s) c = (char)toupper((unsigned char)c);
    return s;
}

// "..\..\DATA\GAMEFLOW\CONVSHPS.PAK" -> "GAMEFLOW_CONVSHPS"
std::string folderName(const std::string &treName) {
    std::string s = treName;
    for (const char *prefix : {"..\\..\\DATA\\", "..\\DATA\\", "DATA\\"}) {
        if (s.rfind(prefix, 0) == 0) {
            s = s.substr(strlen(prefix));
            break;
        }
    }
    const size_t dot = s.find_last_of('.');
    if (dot != std::string::npos) s = s.substr(0, dot);
    for (char &c : s) {
        if (c == '\\' || c == '/' || c == ':' || c == ' ') c = '_';
    }
    return s;
}

// Offsets of the images of an image set entry (same layout RSImageSet::InitFromPakEntry
// reads), or empty if the entry does not look like one.
std::vector<std::pair<uint32_t, uint32_t>> imageRanges(const uint8_t *data, size_t size) {
    std::vector<std::pair<uint32_t, uint32_t>> ranges;
    if (data == nullptr || size < 16) return ranges;
    const uint32_t first = readLE32(data + 4);
    if (first < 8 || first > size || (first % 4) != 0) return ranges;
    std::vector<uint32_t> offsets;
    for (uint32_t pos = 4; pos < first; pos += 4) {
        const uint32_t o = readLE32(data + pos);
        if (o < first || o >= size || (!offsets.empty() && o < offsets.back())) return {};
        offsets.push_back(o);
    }
    for (size_t i = 0; i < offsets.size(); i++) {
        const uint32_t end = (i + 1 < offsets.size()) ? offsets[i + 1] : (uint32_t)size;
        if (end - offsets[i] >= 8) ranges.emplace_back(offsets[i], end - offsets[i]);
    }
    return ranges;
}

bool plausibleHeader(const uint8_t *p, size_t size) {
    if (size < 8) return false;
    if (p[0] == 'L' && p[1] == 'Z') return true;
    const int16_t r = (int16_t)(p[0] | (p[1] << 8)), l = (int16_t)(p[2] | (p[3] << 8));
    const int16_t t = (int16_t)(p[4] | (p[5] << 8)), b = (int16_t)(p[6] | (p[7] << 8));
    const int w = r + 1 + l, h = t + b + 1;
    return w > 0 && h > 0 && w <= 322 && h <= 204 && l >= -320 && t >= -200;
}

} // namespace

int main(int argc, char *argv[]) {
    const std::string iso = argc > 1 ? argv[1] : "./SC.DAT";
    const std::filesystem::path out = argc > 2 ? argv[2] : "./assets/hdpack/_extract";

    AssetManager &assets = AssetManager::getInstance();
    if (!assets.ReadISOImage(iso)) {
        fprintf(stderr, "hdextract: cannot read %s\n", iso.c_str());
        return 1;
    }
    assets.init({"BIGTRE.TRE", "LILTRE.TRE"});

    // default palette of the game
    uint8_t lut[256 * 4];
    memset(lut, 0, sizeof(lut));
    TreEntry *palEntry = assets.GetEntryByName("..\\..\\DATA\\PALETTE\\PALETTE.IFF");
    if (palEntry != nullptr) {
        RSPalette palette;
        palette.initFromFileRam(palEntry->data, palEntry->size);
        VGAPalette *vga = palette.GetColorPalette();
        for (int i = 0; i < 256; i++) {
            lut[i * 4 + 0] = vga->colors[i].r;
            lut[i * 4 + 1] = vga->colors[i].g;
            lut[i * 4 + 2] = vga->colors[i].b;
            lut[i * 4 + 3] = 255;
        }
    } else {
        fprintf(stderr, "hdextract: PALETTE.IFF not found, using a grey ramp\n");
        for (int i = 0; i < 256; i++) lut[i * 4] = lut[i * 4 + 1] = lut[i * 4 + 2] = (uint8_t)i, lut[i * 4 + 3] = 255;
    }

    std::filesystem::create_directories(out);
    std::ofstream index(out / "index.csv");
    index << "archive;entry;image;name;width;height\n";

    std::unordered_set<uint64_t> written;
    size_t found = 0, files = 0;
    std::vector<std::string> names;
    for (auto &kv : assets.treEntries) names.push_back(kv.first);
    std::sort(names.begin(), names.end());

    for (const std::string &name : names) {
        TreEntry *entry = assets.treEntries[name];
        const std::string up = upper(name);
        if (entry == nullptr || entry->data == nullptr ||
            !(up.size() > 4 && (up.compare(up.size() - 4, 4, ".PAK") == 0 || up.compare(up.size() - 4, 4, ".SHP") == 0))) {
            continue;
        }
        PakArchive pak;
        pak.InitFromRAM(name.c_str(), entry->data, entry->size);
        if (!pak.IsReady()) continue;
        const std::string folder = folderName(name);
        for (size_t e = 0; e < pak.GetNumEntries(); e++) {
            PakEntry *pe = pak.GetEntry(e);
            if (pe == nullptr || pe->size == 0) continue;
            auto ranges = imageRanges(pe->data, pe->size);
            for (size_t i = 0; i < ranges.size(); i++) {
                uint8_t *img = pe->data + ranges[i].first;
                if (!plausibleHeader(img, ranges[i].second)) continue;
                RLEShape shape;
                shape.init(img, ranges[i].second);
                const uint8_t *pix = shape.GetExpandedPixels();
                if (!shape.uncompressed || pix == nullptr) continue;
                const int w = shape.GetWidth(), h = shape.GetHeight();
                if (w <= 0 || h <= 0 || w > 322 || h > 204) continue;
                const uint64_t hash = HDReplace::hashPixels(pix, w, h);
                const std::string file = HDReplace::baseName(w, h, hash);
                index << name << ";" << e << ";" << i << ";" << file << ";" << w << ";" << h << "\n";
                found++;
                if (!written.insert(hash).second) continue;
                std::filesystem::create_directories(out / folder);
                if (HDReplace::writePNG((out / folder / (file + ".png")).string(), HDReplace::shapeToImage(pix, w, h, lut))) {
                    files++;
                }
            }
        }
    }
    printf("hdextract: %zu images found, %zu distinct images written to %s\n", found, files, out.string().c_str());
    return 0;
}
