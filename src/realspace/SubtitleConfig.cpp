//
//  SubtitleConfig.cpp
//  libRealSpace
//
//  Keys of the subtitle catalogue and its settings in config.ini ([Language]).
//

#include "Subtitles.h"
#include "AssetManager.h"
#include "PakArchive.h"
#include "../engine/Config.hpp"

static std::string baseName(const std::string &path) {
    size_t slash = path.find_last_of("\\/");
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    size_t dot = name.find_last_of('.');
    if (dot != std::string::npos) {
        name = name.substr(0, dot);
    }
    return name;
}

static std::string lower(std::string s) {
    for (auto &c : s) {
        if (c >= 'A' && c <= 'Z') {
            c = (char)(c - 'A' + 'a');
        }
    }
    return s;
}

std::string SubtitleKeys::gamePrefix() {
    AssetManager &assets = AssetManager::getInstance();
    if (assets.gameflow_filename.find("GAMEFLO2") != std::string::npos) {
        return "to.";
    }
    return "";
}

std::string SubtitleKeys::conversation(const std::string &convPakFile, int conversation, size_t offset) {
    return gamePrefix() + lower(baseName(convPakFile)) + "." + std::to_string(conversation) + "." +
           std::to_string(offset);
}

std::string SubtitleKeys::midgameText(const std::string &key, int index) {
    return gamePrefix() + "mid." + key + "." + std::to_string(index);
}

std::string SubtitleKeys::midgameVoice(PakArchive *pak, int entry) {
    if (pak == nullptr || pak->GetName() == nullptr) {
        return "";
    }
    std::string name = baseName(pak->GetName());
    if (name.find("VOC") == std::string::npos) {
        return "";
    }
    return gamePrefix() + "voc." + name + "." + std::to_string(entry);
}

std::string SubtitleKeys::ui(const std::string &name) {
    return "ui." + name;
}

void SubtitleKeys::configure() {
    Config &config = Config::getInstance();
    SubtitleCatalog &catalog = SubtitleCatalog::getInstance();
    catalog.configure(config.getString("Language", "lang_dir", "./assets/lang"),
                      config.getString("Language", "subtitles", ""));
    catalog.midgame_subtitles = config.getBool("Language", "midgame_subtitles", true);
}
