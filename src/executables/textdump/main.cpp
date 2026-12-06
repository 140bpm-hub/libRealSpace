//
//  neosc_textdump
//  libRealSpace
//
//  Writes a template of the subtitle catalogue from the player's own game data (SC.DAT):
//  every line of the conversations, the texts of the midgames and one entry per spoken midgame line.
//  The template holds the original (English) text of the game; it is meant to be translated locally and must not be
//  shared or committed. See doc/SUBTITLES.md.
//
//  Usage, from the game folder (next to SC.DAT and assets/):
//      neosc_textdump [--out assets/lang/template.txt] [--wav assets/lang/voices] [--no-to]
//

#include "../../strike_commander/precomp.h"
#include "../../realspace/ConvData.h"
#include "../../realspace/RSMidgame.h"
#include "../../realspace/Subtitles.h"
#include "../../commons/PKWareDecompressor.h"
#include <algorithm>
#include <cstring>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>

static const char *convCommand(uint8_t op) {
    switch (op) {
    case CONV_GROUP_SHOT_CHARACTER_TALK:
        return "group";
    case CONV_CLOSEUP:
        return "close-up";
    case CONV_CLOSEUP_CONTINUATION:
        return "close-up (continued)";
    case CONV_SHOW_TEXT:
        return "narration";
    default:
        return "line";
    }
}

// Seconds of sound of a Creative Voice File (8 bit blocks), 0 if it cannot be read.
static float vocSeconds(const uint8_t *voc, size_t size, std::vector<uint8_t> *pcm, int *rate) {
    if (size < 26 || memcmp(voc, "Creative Voice File", 19) != 0) {
        return 0.0f;
    }
    size_t pos = voc[20] | (voc[21] << 8);
    int frequency = 0;
    size_t samples = 0;
    while (pos + 4 <= size) {
        uint8_t type = voc[pos];
        if (type == 0) {
            break;
        }
        size_t length = voc[pos + 1] | (voc[pos + 2] << 8) | (voc[pos + 3] << 16);
        size_t data = pos + 4;
        if (data + length > size) {
            length = size - data;
        }
        if (type == 1 && length >= 2) {
            frequency = 1000000 / (256 - voc[data]);
            if (pcm != nullptr) {
                pcm->insert(pcm->end(), voc + data + 2, voc + data + length);
            }
            samples += length - 2;
        } else if (type == 2) {
            if (pcm != nullptr) {
                pcm->insert(pcm->end(), voc + data, voc + data + length);
            }
            samples += length;
        }
        pos = data + length;
    }
    if (rate != nullptr) {
        *rate = frequency;
    }
    if (frequency == 0) {
        return 0.0f;
    }
    return (float)samples / (float)frequency;
}

static void put16(std::ofstream &out, uint16_t v) {
    out.put((char)(v & 0xFF));
    out.put((char)(v >> 8));
}
static void put32(std::ofstream &out, uint32_t v) {
    put16(out, (uint16_t)(v & 0xFFFF));
    put16(out, (uint16_t)(v >> 16));
}

static bool writeWav(const std::string &path, const std::vector<uint8_t> &pcm, int rate) {
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        return false;
    }
    out.write("RIFF", 4);
    put32(out, (uint32_t)(36 + pcm.size()));
    out.write("WAVEfmt ", 8);
    put32(out, 16);
    put16(out, 1);
    put16(out, 1);
    put32(out, (uint32_t)rate);
    put32(out, (uint32_t)rate);
    put16(out, 1);
    put16(out, 8);
    out.write("data", 4);
    put32(out, (uint32_t)pcm.size());
    out.write((const char *)pcm.data(), (std::streamsize)pcm.size());
    return (bool)out;
}

static void dumpConversations(SubtitleTemplateWriter &writer, AssetManager &assets) {
    TreEntry *convEntry = assets.GetEntryByName(assets.convpak_filename);
    if (convEntry == nullptr) {
        printf("TEXTDUMP: %s not found\n", assets.convpak_filename.c_str());
        return;
    }
    PakArchive convPak;
    convPak.InitFromRAM("CONV.PAK", convEntry->data, convEntry->size);
    writer.section("Conversations (" + assets.convpak_filename + ")");
    size_t lines = 0;
    for (size_t id = 0; id < convPak.GetNumEntries(); id++) {
        PakEntry *entry = convPak.GetEntry(id);
        if (entry == nullptr || entry->size == 0) {
            continue;
        }
        const uint8_t *data = entry->data;
        size_t size = entry->size;
        uint8_t *decompressed = nullptr;
        if (size > 6 && data[5] == 0x06 && data[4] == 0x00) {
            PKWareDecompressor decompressor;
            size_t decompressedSize = 0;
            decompressed = decompressor.DecompressPKWare(data + 4, size - 4, decompressedSize);
            data = decompressed;
            size = decompressedSize;
        }
        ConvData script(data, size);
        if (script.parse() != 0) {
            writer.comment("conversation " + std::to_string(id) + ": cannot be read (" + script.errorMessage() + ")");
            continue;
        }
        bool first = true;
        for (const ConvRecord &record : script.records()) {
            if (record.text.empty()) {
                continue;
            }
            if (first) {
                writer.comment("");
                writer.comment("conversation " + std::to_string(id));
                first = false;
            }
            std::string info = std::string(convCommand(record.op));
            if (!record.name.empty()) {
                info += ", " + record.name;
            }
            if (!record.voice.empty()) {
                info += ", voice " + record.voice;
            }
            writer.comment(info);
            writer.entry(SubtitleKeys::conversation(assets.convpak_filename, (int)id, record.offset), record.text);
            lines++;
        }
    }
    printf("TEXTDUMP: %zu conversation lines from %s\n", lines, assets.convpak_filename.c_str());
}

static void dumpMidgameTexts(SubtitleTemplateWriter &writer, AssetManager &assets) {
    TreEntry *entry = assets.GetEntryByName("..\\..\\DATA\\MIDGAMES\\MIDGAMES.IFF");
    if (entry == nullptr) {
        return;
    }
    RSMidgame db;
    db.InitFromRAM(entry->data, entry->size);
    std::vector<std::string> keys;
    for (auto &pair : db.midgame_texts) {
        keys.push_back(pair.first);
    }
    std::sort(keys.begin(), keys.end());
    writer.section("Midgame texts (MIDGAMES.IFF)");
    writer.comment("Texts drawn in the midgames. Entries marked \"spoken\" are the script of the voices: they help to");
    writer.comment("write the voc.* entries below; they are drawn only where a midgame shows them as text.");
    size_t count = 0;
    for (const std::string &key : keys) {
        const MIDGAME_TEXT &texts = db.midgame_texts[key];
        writer.comment("");
        writer.comment("midgame " + key);
        for (size_t i = 0; i < texts.DATA.size(); i++) {
            bool spoken = std::find(texts.SPOK.begin(), texts.SPOK.end(), texts.DATA[i]) != texts.SPOK.end();
            if (spoken) {
                writer.comment("spoken");
            }
            writer.entry(SubtitleKeys::midgameText(key, (int)i), texts.DATA[i]);
            count++;
        }
    }
    printf("TEXTDUMP: %zu midgame texts\n", count);
}

static void dumpMidgameVoices(SubtitleTemplateWriter &writer, AssetManager &assets, const std::string &wavDir) {
    std::vector<std::string> paks;
    for (auto &pair : assets.treEntries) {
        std::string name = pair.first;
        std::string upper = name;
        std::transform(upper.begin(), upper.end(), upper.begin(), ::toupper);
        if (upper.find("MIDGAMES") != std::string::npos && upper.size() > 7 &&
            upper.compare(upper.size() - 7, 7, "VOC.PAK") == 0) {
            paks.push_back(name);
        }
    }
    std::sort(paks.begin(), paks.end());
    writer.section("Spoken lines of the midgames (subtitles)");
    writer.comment("One entry per voice clip; the original game has no text for them. Leave an entry empty for");
    writer.comment("clips without speech (noises, radio crackle). The length helps to keep a subtitle short.");
    if (!wavDir.empty()) {
        writer.comment("The clips are in " + wavDir + " as WAV files, named like the keys.");
        std::filesystem::create_directories(wavDir);
    }
    size_t count = 0;
    for (const std::string &name : paks) {
        TreEntry *entry = assets.GetEntryByName(name);
        if (entry == nullptr) {
            continue;
        }
        PakArchive pak;
        pak.InitFromRAM(name.c_str(), entry->data, entry->size);
        writer.comment("");
        writer.comment(name);
        for (size_t i = 0; i < pak.GetNumEntries(); i++) {
            PakEntry *clip = pak.GetEntry(i);
            if (clip == nullptr || clip->size == 0) {
                continue;
            }
            std::string key = SubtitleKeys::midgameVoice(&pak, (int)i);
            if (key.empty()) {
                continue;
            }
            std::vector<uint8_t> pcm;
            int rate = 0;
            float seconds = vocSeconds(clip->data, clip->size, wavDir.empty() ? nullptr : &pcm, &rate);
            char info[64];
            snprintf(info, sizeof(info), "%.1f s", seconds);
            writer.comment(info);
            writer.entry(key, "");
            if (!wavDir.empty() && rate > 0) {
                writeWav(wavDir + "/" + key + ".wav", pcm, rate);
            }
            count++;
        }
    }
    printf("TEXTDUMP: %zu midgame voice clips\n", count);
}

static void setPaths(AssetManager &assets, bool to) {
    assets.gameflow_root_path = "..\\..\\DATA\\GAMEFLOW\\";
    assets.gameflow_filename = assets.gameflow_root_path + (to ? "GAMEFLO2.IFF" : "GAMEFLOW.IFF");
    assets.convpak_filename = assets.gameflow_root_path + (to ? "CONV2.PAK" : "CONV.PAK");
}

int main(int argc, char *argv[]) {
    std::string out = "./assets/lang/template.txt";
    std::string wavDir;
    bool withTO = true;
    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        if (arg == "--out" && i + 1 < argc) {
            out = argv[++i];
        } else if (arg == "--wav" && i + 1 < argc) {
            wavDir = argv[++i];
        } else if (arg == "--no-to") {
            withTO = false;
        } else {
            printf("usage: neosc_textdump [--out assets/lang/template.txt] [--wav assets/lang/voices] [--no-to]\n");
            return 1;
        }
    }
    if (!std::filesystem::exists("./SC.DAT")) {
        printf("TEXTDUMP: SC.DAT not found, start neosc_textdump in the game folder\n");
        return 1;
    }
    AssetManager &assets = AssetManager::getInstance();
    assets.SetBase("./assets");

    SubtitleTemplateWriter writer;
    writer.comment("Subtitle catalogue template, made by neosc_textdump from your own copy of the game.");
    writer.comment("It holds the original game text (copyright EA): keep it on your PC, do not share or commit it.");
    writer.comment("To translate: copy it to de.txt (or another language code), replace the text after '=' and set");
    writer.comment("[Language] subtitles = de in assets/config.ini. Delete or leave empty what you do not translate.");
    writer.comment("\\n starts a new line. Umlauts are written as ae/oe/ue/ss on screen (the game fonts have none).");
    writer.section("Engine texts (choices in conversations)");
    writer.entry(SubtitleKeys::ui("accept_mission"), "Accept Mission");
    writer.entry(SubtitleKeys::ui("reject_mission"), "Reject Mission");
    writer.comment("followed by the name of the pilot");
    writer.entry(SubtitleKeys::ui("select_pilot"), "Select");

    assets.ReadISOImage("./SC.DAT");
    assets.init({"BIGTRE.TRE", "LILTRE.TRE", "VOCLIST.TRE"});
    setPaths(assets, false);
    dumpConversations(writer, assets);
    dumpMidgameTexts(writer, assets);
    dumpMidgameVoices(writer, assets, wavDir);

    if (withTO) {
        assets.ReadISOImage("./SC.DAT");
        assets.init({"TOBIGTRE.TRE", "LILTRE.TRE", "TOVOCLST.TRE"});
        setPaths(assets, true);
        writer.section("Tactical Operations");
        dumpConversations(writer, assets);
        dumpMidgameTexts(writer, assets);
        dumpMidgameVoices(writer, assets, wavDir);
    }

    std::filesystem::path outPath(out);
    if (outPath.has_parent_path()) {
        std::filesystem::create_directories(outPath.parent_path());
    }
    if (!writer.save(out)) {
        printf("TEXTDUMP: cannot write %s\n", out.c_str());
        return 1;
    }
    printf("TEXTDUMP: %zu entries written to %s\n", writer.count(), out.c_str());
    return 0;
}
