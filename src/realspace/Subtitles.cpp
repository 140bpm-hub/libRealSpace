//
//  Subtitles.cpp
//  libRealSpace
//

#include "Subtitles.h"
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>

SubtitleCatalog &SubtitleCatalog::getInstance() {
    static SubtitleCatalog instance;
    return instance;
}

void SubtitleCatalog::clear() {
    this->entries.clear();
    this->placeholder.clear();
}

bool SubtitleCatalog::configure(const std::string &dir, const std::string &lang) {
    if (this->configured && dir == this->dir && lang == this->lang) {
        return true;
    }
    this->configured = true;
    this->dir = dir;
    this->lang = lang;
    this->clear();
    if (lang.empty() || lang == "original" || lang == "en_original") {
        return true;
    }
    std::string path = dir + "/" + lang + ".txt";
    bool ok = this->loadFromFile(path);
    printf("SUBTITLES: language \"%s\", %s: %zu entries%s\n", lang.c_str(), path.c_str(), this->entries.size(),
           ok ? "" : " (file not found)");
    return ok;
}

bool SubtitleCatalog::loadFromFile(const std::string &path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return false;
    }
    std::stringstream buffer;
    buffer << file.rdbuf();
    this->loadFromString(buffer.str());
    return true;
}

static std::string trim(const std::string &s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r')) {
        start++;
    }
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r')) {
        end--;
    }
    return s.substr(start, end - start);
}

void SubtitleCatalog::loadFromString(const std::string &content) {
    std::string text = content;
    // UTF-8 byte order mark
    if (text.size() >= 3 && (uint8_t)text[0] == 0xEF && (uint8_t)text[1] == 0xBB && (uint8_t)text[2] == 0xBF) {
        text = text.substr(3);
    }
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        std::string trimmed = trim(line);
        if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';') {
            continue;
        }
        size_t eq = trimmed.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string key = trim(trimmed.substr(0, eq));
        std::string value = trim(trimmed.substr(eq + 1));
        if (key.empty() || value.empty()) {
            continue;
        }
        if (key == "*placeholder") {
            this->placeholder = toFontCharset(unescape(value));
            continue;
        }
        this->entries[key] = toFontCharset(unescape(value));
    }
}

const std::string *SubtitleCatalog::find(const std::string &key) const {
    auto it = this->entries.find(key);
    if (it == this->entries.end()) {
        return nullptr;
    }
    return &it->second;
}

std::string SubtitleCatalog::text(const std::string &key, const std::string &fallback) const {
    const std::string *found = this->find(key);
    if (found != nullptr) {
        return *found;
    }
    if (!this->placeholder.empty()) {
        return this->placeholder + " " + fallback;
    }
    return fallback;
}

std::string SubtitleCatalog::spoken(const std::string &key) const {
    const std::string *found = this->find(key);
    if (found != nullptr) {
        return *found;
    }
    if (!this->placeholder.empty()) {
        return this->placeholder + " " + key;
    }
    return "";
}

std::string SubtitleCatalog::escape(const std::string &text) {
    std::string out;
    for (char c : text) {
        if (c == '\\') {
            out += "\\\\";
        } else if (c == '\n') {
            out += "\\n";
        } else if (c == '\r') {
            continue;
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string SubtitleCatalog::unescape(const std::string &text) {
    std::string out;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '\\' && i + 1 < text.size()) {
            char next = text[i + 1];
            if (next == 'n') {
                out.push_back('\n');
                i++;
                continue;
            }
            if (next == '\\') {
                out.push_back('\\');
                i++;
                continue;
            }
        }
        out.push_back(text[i]);
    }
    return out;
}

// Next code point of a UTF-8 string; a byte that does not start a valid sequence is read as Latin-1.
static uint32_t nextCodePoint(const std::string &s, size_t &i) {
    uint8_t c = (uint8_t)s[i];
    if (c < 0x80) {
        i++;
        return c;
    }
    int extra = 0;
    uint32_t cp = 0;
    if ((c & 0xE0) == 0xC0) {
        extra = 1;
        cp = c & 0x1F;
    } else if ((c & 0xF0) == 0xE0) {
        extra = 2;
        cp = c & 0x0F;
    } else if ((c & 0xF8) == 0xF0) {
        extra = 3;
        cp = c & 0x07;
    } else {
        i++;
        return c;
    }
    if (i + extra >= s.size()) {
        i++;
        return c;
    }
    for (int k = 1; k <= extra; k++) {
        uint8_t cc = (uint8_t)s[i + k];
        if ((cc & 0xC0) != 0x80) {
            i++;
            return c;
        }
        cp = (cp << 6) | (cc & 0x3F);
    }
    i += extra + 1;
    return cp;
}

std::string SubtitleCatalog::toFontCharset(const std::string &utf8) {
    std::string out;
    size_t i = 0;
    while (i < utf8.size()) {
        uint32_t cp = nextCodePoint(utf8, i);
        if (cp == '\n') {
            out.push_back('\n');
            continue;
        }
        if (cp == '\t') {
            out.push_back(' ');
            continue;
        }
        if (cp >= 32 && cp < 127) {
            out.push_back((char)cp);
            continue;
        }
        switch (cp) {
        case 0xE4: out += "ae"; break;
        case 0xF6: out += "oe"; break;
        case 0xFC: out += "ue"; break;
        case 0xC4: out += "Ae"; break;
        case 0xD6: out += "Oe"; break;
        case 0xDC: out += "Ue"; break;
        case 0xDF: out += "ss"; break;
        case 0x1E9E: out += "SS"; break;
        case 0xE0: case 0xE1: case 0xE2: case 0xE3: case 0xE5: out += "a"; break;
        case 0xC0: case 0xC1: case 0xC2: case 0xC3: case 0xC5: out += "A"; break;
        case 0xE7: out += "c"; break;
        case 0xC7: out += "C"; break;
        case 0xE8: case 0xE9: case 0xEA: case 0xEB: out += "e"; break;
        case 0xC8: case 0xC9: case 0xCA: case 0xCB: out += "E"; break;
        case 0xEC: case 0xED: case 0xEE: case 0xEF: out += "i"; break;
        case 0xCC: case 0xCD: case 0xCE: case 0xCF: out += "I"; break;
        case 0xF1: out += "n"; break;
        case 0xD1: out += "N"; break;
        case 0xF2: case 0xF3: case 0xF4: case 0xF5: case 0xF8: out += "o"; break;
        case 0xD2: case 0xD3: case 0xD4: case 0xD5: case 0xD8: out += "O"; break;
        case 0xF9: case 0xFA: case 0xFB: out += "u"; break;
        case 0xD9: case 0xDA: case 0xDB: out += "U"; break;
        case 0xA0: case 0x2009: case 0x202F: out += " "; break;
        case 0x201E: case 0x201C: case 0x201D: case 0xAB: case 0xBB: out += "\""; break;
        case 0x201A: case 0x2018: case 0x2019: case 0x2039: case 0x203A: out += "'"; break;
        case 0x2013: case 0x2014: case 0x2212: out += "-"; break;
        case 0x2026: out += "..."; break;
        default:
            if (cp >= 32) {
                out += "?";
            }
            break;
        }
    }
    return out;
}

void SubtitleTemplateWriter::section(const std::string &title) {
    this->lines.push_back("");
    this->lines.push_back("# ---- " + title + " ----");
}

void SubtitleTemplateWriter::comment(const std::string &text) {
    std::istringstream parts(text);
    std::string part;
    while (std::getline(parts, part)) {
        this->lines.push_back("# " + part);
    }
}

void SubtitleTemplateWriter::entry(const std::string &key, const std::string &original) {
    if (!this->keys.insert(key).second) {
        return;
    }
    this->lines.push_back(key + " = " + SubtitleCatalog::escape(original));
}

std::string SubtitleTemplateWriter::str() const {
    std::string out;
    for (const std::string &line : this->lines) {
        out += line;
        out += "\n";
    }
    return out;
}

bool SubtitleTemplateWriter::save(const std::string &path) const {
    std::ofstream file(path, std::ios::binary);
    if (!file) {
        return false;
    }
    file << this->str();
    return (bool)file;
}
