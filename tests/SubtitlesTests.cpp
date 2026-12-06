#include <gtest/gtest.h>
#include "realspace/Subtitles.h"

TEST(SubtitlesTest, UmlautsBecomeFontCharacters) {
    EXPECT_EQ(SubtitleCatalog::toFontCharset("Grüße aus Köln, Ärger über Öl"), "Gruesse aus Koeln, Aerger ueber Oel");
    EXPECT_EQ(SubtitleCatalog::toFontCharset("\xE2\x80\x9EHallo\xE2\x80\x9C \xE2\x80\x93 na\xE2\x80\xA6"), "\"Hallo\" - na...");
    EXPECT_EQ(SubtitleCatalog::toFontCharset("caf\xC3\xA9"), "cafe");
    // Latin-1 byte (file saved as ANSI) is read as Latin-1
    EXPECT_EQ(SubtitleCatalog::toFontCharset("f\xFCr"), "fuer");
    EXPECT_EQ(SubtitleCatalog::toFontCharset("\xE4\xBD\xA0"), "?");
}

TEST(SubtitlesTest, ParsesCatalogue) {
    SubtitleCatalog &catalog = SubtitleCatalog::getInstance();
    catalog.clear();
    catalog.loadFromString("\xEF\xBB\xBF# comment\n"
                           "conv.3.120 = Willkommen an Bord, $C.\r\n"
                           "  voc.MID2VOC.4=Zeile eins\\nZeile zwei  \n"
                           "conv.3.200 =\n"
                           "; other comment\n"
                           "broken line without equals\n"
                           "ui.accept_mission = Auftrag annehmen = sofort\n");
    EXPECT_EQ(catalog.size(), 3u);
    EXPECT_TRUE(catalog.active());
    EXPECT_EQ(catalog.text("conv.3.120", "Welcome"), "Willkommen an Bord, $C.");
    EXPECT_EQ(catalog.text("voc.MID2VOC.4", ""), "Zeile eins\nZeile zwei");
    EXPECT_EQ(catalog.text("conv.3.200", "Original"), "Original");
    EXPECT_EQ(catalog.text("missing", "Original"), "Original");
    EXPECT_EQ(catalog.text("ui.accept_mission", ""), "Auftrag annehmen = sofort");
    EXPECT_EQ(catalog.find("missing"), nullptr);
    catalog.clear();
    EXPECT_FALSE(catalog.active());
}

TEST(SubtitlesTest, EscapeRoundTrip) {
    std::string text = "a\\b\nc";
    EXPECT_EQ(SubtitleCatalog::escape(text), "a\\\\b\\nc");
    EXPECT_EQ(SubtitleCatalog::unescape(SubtitleCatalog::escape(text)), text);
}

TEST(SubtitlesTest, TemplateWriterSkipsDuplicateKeys) {
    SubtitleTemplateWriter writer;
    writer.section("Test");
    writer.comment("two\nlines");
    writer.entry("conv.1.2", "Hello\nworld");
    writer.entry("conv.1.2", "again");
    EXPECT_EQ(writer.count(), 1u);
    EXPECT_EQ(writer.str(), "\n# ---- Test ----\n# two\n# lines\nconv.1.2 = Hello\\nworld\n");
    SubtitleCatalog &catalog = SubtitleCatalog::getInstance();
    catalog.clear();
    catalog.loadFromString(writer.str());
    EXPECT_EQ(catalog.text("conv.1.2", ""), "Hello\nworld");
    catalog.clear();
}

TEST(SubtitlesTest, PlaceholderMarksUntranslatedTexts) {
    SubtitleCatalog &catalog = SubtitleCatalog::getInstance();
    catalog.clear();
    catalog.loadFromString("*placeholder = [DE]\nconv.1.2 = Übersetzt\n");
    EXPECT_TRUE(catalog.active());
    EXPECT_EQ(catalog.size(), 1u);
    EXPECT_EQ(catalog.text("conv.1.2", "Translated"), "Uebersetzt");
    EXPECT_EQ(catalog.text("conv.1.3", "Original"), "[DE] Original");
    EXPECT_EQ(catalog.spoken("voc.MID2VOC.4"), "[DE] voc.MID2VOC.4");
    catalog.clear();
    EXPECT_EQ(catalog.spoken("voc.MID2VOC.4"), "");
    EXPECT_EQ(catalog.text("conv.1.3", "Original"), "Original");
}
