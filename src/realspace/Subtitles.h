//
//  Subtitles.h
//  libRealSpace
//
//  Text catalogue for subtitles and translated dialogue (conversations, midgames).
//
//  The catalogue reads one UTF-8 text file per language, e.g. ./assets/lang/de.txt, at run time.
//  No game text ships with the engine: the files are made locally from the player's own game data
//  with neosc_textdump (see doc/SUBTITLES.md) and translated there.
//
//  File format (one entry per line):
//      # comment
//      conv.12.345 = Text of the line
//      voc.MID2VOC.3 = Spoken line of a midgame\nsecond line
//  "\n" starts a new line, "\\" is a backslash. An empty value keeps the original text.
//  Test mode: the special entry "*placeholder = [DE]" puts that mark before every text without a translation and
//  shows "[DE] <key>" for spoken midgame lines, to check display and timing without any game text.
//

#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

class SubtitleCatalog {
public:
    static SubtitleCatalog &getInstance();

    // Language code of the active catalogue ("" = original game text). Loads <dir>/<lang>.txt again only if
    // lang or dir changed since the last call. Returns false if the file could not be read (catalogue stays empty).
    bool configure(const std::string &dir, const std::string &lang);
    bool loadFromFile(const std::string &path);
    void loadFromString(const std::string &content);
    void clear();

    const std::string &language() const { return this->lang; }
    bool active() const { return !this->entries.empty() || !this->placeholder.empty(); }
    size_t size() const { return this->entries.size(); }

    // Translation of key, converted to the 7-bit character set of the game fonts; nullptr if there is none.
    const std::string *find(const std::string &key) const;
    // Subtitle of a spoken line that has no original text: the translation, in test mode "<mark> <key>", else "".
    std::string spoken(const std::string &key) const;
    // Translation of key, or fallback if the catalogue has none.
    std::string text(const std::string &key, const std::string &fallback) const;

    // Show the spoken lines of the midgames as subtitles (they have no text in the original game).
    bool midgame_subtitles{false};

    // UTF-8 to the characters the original fonts have (ASCII 32..126): umlauts become ae/oe/ue/ss,
    // typographic quotes and dashes become plain ones, anything else unknown becomes '?'.
    static std::string toFontCharset(const std::string &utf8);
    // Escapes for one line of a catalogue file and back.
    static std::string escape(const std::string &text);
    static std::string unescape(const std::string &text);

private:
    SubtitleCatalog() = default;
    std::map<std::string, std::string> entries;
    std::string placeholder;
    std::string lang;
    std::string dir;
    bool configured{false};
};

// Writes a catalogue template: every key with its original text, grouped in sections.
class SubtitleTemplateWriter {
public:
    void section(const std::string &title);
    void comment(const std::string &text);
    void entry(const std::string &key, const std::string &original);
    bool save(const std::string &path) const;
    std::string str() const;
    size_t count() const { return this->keys.size(); }

private:
    std::vector<std::string> lines;
    std::set<std::string> keys;
};

class PakArchive;

// Keys of the catalogue and the link to config.ini and the loaded game (SubtitleConfig.cpp).
namespace SubtitleKeys {
// "" for Strike Commander, "to." for Tactical Operations (from the gameflow file that is loaded).
std::string gamePrefix();
// Line of a conversation script: conv.<conversation>.<byte offset of the record> (conv2.* for CONV2.PAK).
std::string conversation(const std::string &convPakFile, int conversation, size_t offset);
// Text line of a midgame (MIDGAMES.IFF): mid.<key>.<index>
std::string midgameText(const std::string &key, int index);
// Spoken line of a midgame: voc.<voice archive>.<entry>, e.g. voc.MID2VOC.3; "" if the archive holds no voices.
std::string midgameVoice(PakArchive *pak, int entry);
// Texts of the engine itself (choice labels of the conversations): ui.<name>
std::string ui(const std::string &name);
// Reads [Language] of config.ini and loads the catalogue if needed.
void configure();
} // namespace SubtitleKeys
