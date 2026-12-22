// Minimal dependency-free tests for the core logic.
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "core/field_value.h"
#include "core/image.h"
#include "core/skin_builder.h"
#include "core/storage.h"
#include "core/track_editor.h"
#include "core/word_list.h"

using namespace tagbuttons;

static int g_failures = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
            ++g_failures;                                                    \
        }                                                                    \
    } while (0)

#define CHECK_EQ(a, b)                                                                 \
    do {                                                                               \
        const auto& va = (a);                                                          \
        const auto& vb = (b);                                                          \
        if (!(va == vb)) {                                                             \
            std::printf("FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, #a, #b);        \
            ++g_failures;                                                              \
        }                                                                              \
    } while (0)

static void TestParseWordList() {
    const WordList list = ParseWordList("hip-hop\nR&B\npop\n\nlyrics\ninstrumental\n");
    CHECK_EQ(list.size(), size_t(2));
    CHECK_EQ(list[0], (WordGroup{"hip-hop", "R&B", "pop"}));
    CHECK_EQ(list[1], (WordGroup{"lyrics", "instrumental"}));
    CHECK_EQ(CountWords(list), size_t(5));
    CHECK_EQ(*WordAt(list, 3), std::string("lyrics"));
    CHECK(WordAt(list, 5) == nullptr);

    CHECK(ParseWordList("").empty());
    // Written in the current format: one tag per line, groups split by an
    // empty line.
    CHECK_EQ(SerializeWordList(list),
             std::string("hip-hop\nR&B\npop\n\nlyrics\ninstrumental"));

    // Current format: several empty lines count as one, empty lines at the
    // start and the end are dropped, whitespace and CR around lines too.
    const WordList lines =
        ParseWordList("\r\n\n  hip-hop \r\nR&B\r\npop\r\n\r\n\n \nlyrics\ninstrumental\n\n\n");
    CHECK_EQ(lines, list);
    CHECK_EQ(ParseWordList(SerializeWordList(list)), list);
    CHECK(ParseWordList("\n \n\n").empty());
    // A line is one tag, spaces inside it included.
    CHECK_EQ(ParseWordList("deep house\nlo fi"), (WordList{{"deep house", "lo fi"}}));
    // A comma or bar is part of the tag (user report: "Peak,Time" broke the
    // whole list); a single line with one is one tag too.
    CHECK_EQ(ParseWordList("Peak,Time"), (WordList{{"Peak,Time"}}));
    CHECK(ParseWordList("Early\nPeak,Time\n\nA|B\n") ==
          (WordList{{"Early", "Peak,Time"}, {"A|B"}}));
}

static void TestAddRemoveWord() {
    WordList list = ParseWordList("a\nb\n\nc");
    CHECK(AddWord(list, " d "));
    CHECK_EQ(list[1], (WordGroup{"c", "d"}));
    CHECK(!AddWord(list, "A"));      // duplicate, case-insensitive
    CHECK(!AddWord(list, "   "));
    CHECK(AddWord(list, "x, y | z"));  // ',' and '|' are part of a tag
    CHECK_EQ(list[1].back(), std::string("x, y | z"));

    CHECK(RemoveWordAt(list, 4));    // "x, y | z"
    CHECK(RemoveWordAt(list, 2));    // "c"
    CHECK(RemoveWordAt(list, 2));    // "d" -> second group disappears
    CHECK_EQ(list.size(), size_t(1));
    CHECK(!RemoveWordAt(list, 5));

    WordList empty;
    CHECK(AddWord(empty, "first"));
    CHECK_EQ(SerializeWordList(empty), std::string("first"));
}

static void TestMoveWord() {
    WordList list = ParseWordList("a\nb\n\nc");
    size_t i = 1;  // b
    CHECK(MoveWord(list, i, -1));
    CHECK_EQ(SerializeWordList(list), SerializeWordList(ParseWordList("b\na\n\nc")));
    CHECK_EQ(i, size_t(0));
    CHECK(!MoveWord(list, i, -1));  // already first
    i = 1;                          // a, last of group 1
    CHECK(MoveWord(list, i, 1));    // crosses into group 2
    CHECK_EQ(SerializeWordList(list), SerializeWordList(ParseWordList("b\n\na\nc")));
    CHECK_EQ(i, size_t(1));
    i = 0;                          // b alone: crossing drops its group
    CHECK(MoveWord(list, i, 1));
    CHECK_EQ(SerializeWordList(list), SerializeWordList(ParseWordList("b\na\nc")));
    i = 1;                          // a
    CHECK(MoveWordToNewGroup(list, i));
    CHECK_EQ(SerializeWordList(list), SerializeWordList(ParseWordList("b\nc\n\na")));
    CHECK_EQ(i, size_t(2));
    CHECK(!MoveWordToNewGroup(list, i));  // already alone
    CHECK(AddWordAfter(list, 0, "x"));
    CHECK_EQ(SerializeWordList(list), SerializeWordList(ParseWordList("b\nx\nc\n\na")));
    CHECK(!AddWordAfter(list, 0, "a"));   // duplicate
}

static void TestToggleWord() {
    bool added = false;
    CHECK_EQ(ToggleWord("", "pop", ',', &added), std::string("pop"));
    CHECK(added);
    CHECK_EQ(ToggleWord("rock, jazz", "pop", ','), std::string("rock, jazz, pop"));
    CHECK_EQ(ToggleWord("rock, Pop, jazz", "pop", ',', &added), std::string("rock, jazz"));
    CHECK(!added);
    CHECK_EQ(ToggleWord("  rock ,jazz,, ", "x", ','), std::string("rock, jazz, x"));
    CHECK(FieldContainsWord("R&B, pop", "r&b", ','));
    CHECK(!FieldContainsWord("hip-hop", "hip", ','));
    CHECK_EQ(ToggleWord("a b", "c", ' '), std::string("a b c"));
}

// Fake VirtualDJ: a browser selection, a sidelist and one field per track.
class FakeHost : public IHost {
public:
    std::vector<std::string> selection;  // field values of selected tracks
    std::vector<std::string> sidelist;
    bool sideviewShowsSidelist = false;
    size_t cursor = 0;
    std::vector<std::string> log;
    std::string property = "user 1";  // field the fake serves
    bool failReads = false;           // get_browsed_song fails

    bool Send(const std::string& s) override {
        log.push_back(s);
        if (s == "sideview sidelist") {
            sideviewShowsSidelist = true;
        } else if (s == "sidelist_add") {
            sidelist.insert(sidelist.end(), selection.begin(), selection.end());
        } else if (s == "sidelist_clear") {
            sidelist.clear();
        } else if (s == "browser_scroll 'top'") {
            cursor = 0;
        } else if (s == "browser_scroll +1") {
            ++cursor;
        } else if (s.rfind("browsed_song '" + property + "' ", 0) == 0) {
            std::string v = s.substr(("browsed_song '" + property + "' ").size());
            sidelist.at(cursor) = v.substr(1, v.size() - 2);
            written.push_back(sidelist.at(cursor));
        }
        return true;
    }
    bool QueryNumber(const std::string& s, double& r) override {
        if (s == "file_count sideview" && sideviewShowsSidelist) {
            r = static_cast<double>(sidelist.size());
            return true;
        }
        return false;
    }
    bool QueryString(const std::string& s, std::string& r) override {
        if (!failReads && s == "get_browsed_song '" + property + "'") {
            r = sidelist.at(cursor);
            return true;
        }
        return false;
    }
    std::vector<std::string> written;
};

static void TestToggleOnSelection() {
    FakeHost host;
    host.selection = {"rock", "pop, rock", ""};
    // Mixed: add where missing, keep where present.
    std::vector<std::string> after;
    const ApplyResult r = ToggleWordOnSelection(host, TagField::User1, "pop", ',', &after);
    CHECK(r.status == ApplyStatus::Ok);
    CHECK_EQ(r.tracksChanged, 2);
    CHECK_EQ(host.written, (std::vector<std::string>{"rock, pop", "pop"}));
    CHECK_EQ(after, (std::vector<std::string>{"rock, pop", "pop, rock", "pop"}));
    CHECK(StateOf(after, "pop", ',') == WordState::On);
    CHECK(host.sidelist.empty());

    // On: remove from all.
    FakeHost all;
    all.selection = {"pop", "rock, pop"};
    ToggleWordOnSelection(all, TagField::User1, "pop", ',', &after);
    CHECK_EQ(all.written, (std::vector<std::string>{"", "rock"}));
    CHECK(StateOf(after, "pop", ',') == WordState::Off);

    // Comment form: "#word" tags separated by spaces, other text kept.
    FakeHost tags;
    tags.selection = {"#rock nice", "#pop", ""};
    ToggleWordOnSelection(tags, TagField::User1, MakeHashtag("pop"), ' ', &after);
    CHECK_EQ(after, (std::vector<std::string>{"#rock nice #pop", "#pop", "#pop"}));
    tags.selection = after;  // the fake does not copy writes back to the browser
    ToggleWordOnSelection(tags, TagField::User1, MakeHashtag("pop"), ' ', &after);
    CHECK_EQ(after, (std::vector<std::string>{"#rock nice", "", ""}));

    // Scan reads without writing.
    FakeHost scan;
    scan.selection = {"a, b", "b"};
    std::vector<std::string> values;
    CHECK(ScanSelection(scan, TagField::User1, values).status == ApplyStatus::Ok);
    CHECK_EQ(values, (std::vector<std::string>{"a, b", "b"}));
    CHECK(scan.written.empty());
    CHECK(StateOf(values, "a", ',') == WordState::Mixed);
    CHECK(StateOf(values, "b", ',') == WordState::On);
    CHECK(StateOf(values, "c", ',') == WordState::Off);

    FakeHost busy;
    busy.sidelist = {"user track"};
    busy.selection = {"rock"};
    CHECK(ToggleWordOnSelection(busy, TagField::User1, "pop", ',').status ==
          ApplyStatus::SidelistNotEmpty);
    CHECK_EQ(busy.sidelist.size(), size_t(1));  // untouched

    FakeHost none;
    CHECK(ToggleWordOnSelection(none, TagField::User1, "pop", ',').status ==
          ApplyStatus::NothingSelected);

    FakeHost quotes;
    quotes.selection = {"it's \"x\""};
    const ApplyResult q = ToggleWordOnSelection(quotes, TagField::User1, "pop", ',');
    CHECK_EQ(q.tracksSkipped, 1);
    CHECK_EQ(q.tracksChanged, 0);

    FakeHost injected;
    injected.selection = {"rock `sidelist_clear`", "line\nbreak"};
    const ApplyResult inj = ToggleWordOnSelection(injected, TagField::User1, "pop", ',');
    CHECK_EQ(inj.tracksSkipped, 2);
    CHECK_EQ(inj.tracksChanged, 0);
    for (const std::string& command : injected.log) {
        CHECK(command.find('`') == std::string::npos);
        CHECK(command.find('\n') == std::string::npos);
    }
}

static void TestMakeHashtag() {
    CHECK_EQ(MakeHashtag("lyrics"), std::string("#lyrics"));
    CHECK_EQ(MakeHashtag("#lyrics"), std::string("#lyrics"));
    CHECK_EQ(MakeHashtag("Peak Time"), std::string("#Peak_Time"));
    CHECK_EQ(MakeHashtag("Male  Vocal"), std::string("#Male__Vocal"));
    CHECK(StateOf({"#Peak_Time #pop"}, MakeHashtag("Peak Time"), ' ') == WordState::On);
}

static void TestWindowMode() {
    // The image is the flat background plus drawn icon sprites to its right.
    SkinOptions options;
    options.actionFor = [](UiCommand c, size_t) { return "cmd " + std::to_string(static_cast<int>(c)); };
    const WordList list = ParseWordList("a\nb");
    const Skin skin = BuildSkin(list, options);
    CHECK(skin.image.width > skin.width);
    CHECK_EQ(skin.image.height, skin.height);
    CHECK(EncodePng(skin.image).size() < 8192);
    // Icon sprites of different rows share columns (header: 3 icons, settings
    // row: reload and the check box), two states each.
    CHECK(skin.image.width <= skin.width + 2 * (22 + 22 + 30));
    CHECK(skin.xml.find("<square") == std::string::npos);

    // Daylight: light buttons, dark text.
    options.colorScheme = 2;
    const Skin light = BuildSkin(list, options);
    CHECK(light.xml.find("<off color=\"#EEEEEE\"") != std::string::npos);
    CHECK(light.xml.find("<off color=\"#2F3034\"") == std::string::npos);
    CHECK(light.xml.find("color=\"#000000\"") != std::string::npos);
    CHECK(light.xml.find("color=\"#FFFFFF\"") == std::string::npos);

    // Background, title bar and lines from the default skin's scheme
    // (Skins\Default\Pro.xml), buttons in the plugin's own look (light ones
    // for Daylight).
    const Color titleBars[4] = {0x323336FFu, 0x262628FFu, 0xD7D7D7FFu, 0x262628FFu};
    const Color backgrounds[4] = {0x131315FFu, 0x0D0E10FFu, 0xEEEEEEFFu, 0x0D0E10FFu};  // "display"
    const char* lines[4] = {"#454545", "#454545", "#BCBCBC", "#282828"};
    const char* buttonOff[4] = {"#2F3034", "#2F3034", "#EEEEEE", "#2F3034"};
    for (int scheme = 0; scheme < 4; ++scheme) {
        options.colorScheme = scheme;
        const Skin std = BuildSkin(list, options);
        CHECK(std.image.At(0, std.height - 1) == backgrounds[scheme]);
        CHECK(std.image.At(0, 0) == titleBars[scheme]);
        CHECK(std.xml.find(std::string("<off color=\"") + lines[scheme] + "\"") !=
              std::string::npos);
        CHECK(std.xml.find(std::string("<off color=\"") + buttonOff[scheme] + "\"") !=
              std::string::npos);
        CHECK(std.xml.find("radius=\"5\"") != std::string::npos);
    }

    // Window header: title, Refresh, gear, pin (effect_dock_gui) and close.
    options.actionFor = [](UiCommand c, size_t) {
        if (c == UiCommand::DockWindow) return std::string("effect_dock_gui");
        if (c == UiCommand::CloseWindow) return std::string("effect_show_gui");
        return "cmd " + std::to_string(static_cast<int>(c));
    };
    const Skin header = BuildSkin(list, options);
    CHECK(header.xml.find("text=\"Tag Buttons\"") != std::string::npos);
    CHECK(header.xml.find("action=\"effect_dock_gui\"") != std::string::npos);
    CHECK(header.xml.find("action=\"effect_show_gui\"") != std::string::npos);
    CHECK(header.xml.find("sysicon=\"settings\"") != std::string::npos);
    CHECK(header.xml.find("sysicon=\"close\"") != std::string::npos);
}

static void TestStrings() {
    CHECK(LanguageFromSetting("Russian") == Language::Russian);
    CHECK(LanguageFromSetting("Ukrainian") == Language::Ukrainian);
    CHECK(LanguageFromSetting("English") == Language::English);
    CHECK(LanguageFromSetting("") == Language::English);
    CHECK(LanguageFromSetting("Klingon") == Language::English);
    // Names of the language files of a VirtualDJ 8 install.
    CHECK(LanguageFromSetting("Spanish") == Language::Spanish);
    CHECK(LanguageFromSetting("French") == Language::French);
    CHECK(LanguageFromSetting("Italian") == Language::Italian);
    CHECK(LanguageFromSetting("German") == Language::German);
    CHECK(LanguageFromSetting("Portuguese") == Language::Portuguese);
    CHECK(LanguageFromSetting("Dutch") == Language::Dutch);
    CHECK(LanguageFromSetting("Greek") == Language::Greek);
    CHECK(LanguageFromSetting("Arabic") == Language::Arabic);
    CHECK(LanguageFromSetting("Japanese") == Language::Japanese);
    CHECK(LanguageFromSetting("Chinese (simplified)") == Language::Chinese);
    // Native names and ISO codes, any case.
    CHECK(LanguageFromSetting(u8"Español") == Language::Spanish);
    CHECK(LanguageFromSetting("Deutsch") == Language::German);
    CHECK(LanguageFromSetting("UK") == Language::Ukrainian);
    CHECK(LanguageFromSetting("zh") == Language::Chinese);
    // Missing arguments leave the placeholder as is.
    CHECK(Tr(Language::English, Text::AddedButton, {}).find("{0}") != std::string::npos);
    CHECK_EQ(Tr(Language::English, Text::WordAdded, {"pop", "3"}),
             std::string("'pop' added to 3 track(s)"));
    CHECK(Tr(Language::Ukrainian, Text::DoneTip) != Tr(Language::English, Text::DoneTip));
    // Every text exists in every language, with the same placeholders.
    for (int t = 0; t < static_cast<int>(Text::Count); ++t) {
        const std::string english = Tr(Language::English, static_cast<Text>(t));
        for (int l = 0; l < kLanguageCount; ++l) {
            const std::string text = Tr(static_cast<Language>(l), static_cast<Text>(t));
            CHECK(!text.empty());
            for (const char* token : {"{0}", "{1}"}) {
                CHECK((english.find(token) == std::string::npos) ==
                      (text.find(token) == std::string::npos));
            }
        }
    }
}

static void TestSkin() {
    SkinOptions options;
    options.actionFor = [](UiCommand c, size_t i) {
        return "cmd " + std::to_string(static_cast<int>(c)) + " " + std::to_string(i);
    };
    const WordList list = ParseWordList("hip-hop\nR&B\n\nlyrics");
    const Skin skin = BuildSkin(list, options);
    const std::string& xml = skin.xml;
    CHECK(xml.find("<skin ") == 0);
    CHECK(xml.find("R&amp;B") != std::string::npos);
    CHECK(xml.find("R&B") == std::string::npos);
    CHECK(xml.find("cmd 0 2") != std::string::npos);  // toggle for "lyrics"
    CHECK(xml.find("format=") == std::string::npos);  // literal text only
    // Buttons drawn by the skin engine as coloured rounded squares; only the
    // drawn header icons (refresh, pin) use image coordinates.
    CHECK_EQ(skin.image.height, skin.height);
    CHECK(xml.find("<off color=\"#2F3034\" shape=\"square\" border=\"#0A0A0A\" "
                   "border_size=\"1\" radius=\"5\"/>") != std::string::npos);
    // Group separators are 1 px buttons without a border.
    CHECK(xml.find("tagbuttons_noop") != std::string::npos);
    CHECK(xml.find("<off color=\"#454545\" shape=\"square\" border=\"#454545\" "
                   "border_size=\"0\" radius=\"0\"/>") != std::string::npos);
    CHECK(xml.find("<textzone visibility=\"var_equal &apos;tagbuttons_sep") == std::string::npos);

    // Both views are in one skin.
    const Skin& settings = skin;
    // Field button: one per field, picked by tagbuttons_field.
    CHECK(settings.xml.find("text=\"Field: Comment\"") != std::string::npos);
    CHECK(settings.xml.find("text=\"Field: User 1\"") != std::string::npos);
    CHECK(settings.xml.find("text=\"Field: User 2\"") != std::string::npos);
    CHECK(settings.xml.find("var_equal &apos;tagbuttons_field&apos; 2") != std::string::npos);
    CHECK(NextField(TagField::Comment) == TagField::User1);
    CHECK(NextField(TagField::User2) == TagField::Comment);
    // The header check mark replaces the "Done" button.
    CHECK(settings.xml.find("text=\"Done\"") == std::string::npos);
    // "Debug log" check box (one button per state) and its label; Reload is
    // an icon without text.
    CHECK(settings.xml.find("var_equal &apos;tagbuttons_debug_log&apos; 0") != std::string::npos);
    CHECK(settings.xml.find("var_equal &apos;tagbuttons_debug_log&apos; 1") != std::string::npos);
    CHECK(settings.xml.find("text=\"Debug log\"") != std::string::npos);
    CHECK(settings.xml.find("text=\"Reload\"") == std::string::npos);

    // Groups start on new rows: hip-hop, R&B, -, - | lyrics, -, -, -
    const auto slots = SettingsSlots(list, 1);
    CHECK_EQ(slots.size(), size_t(8));
    CHECK(slots[1].kind == SlotKind::Selected);
    CHECK(slots[2].kind == SlotKind::Hidden);
    CHECK_EQ(slots[4].wordIndex, 2);
    CHECK_EQ(SettingsGroupStarts(list), (std::vector<bool>{false, true}));
    CHECK_EQ(SettingsSlotCapacity(list), 16);
}

static void TestPng() {
    // CRC-32 check value from the PNG specification test vector.
    const char* digits = "123456789";
    CHECK_EQ(Crc32(reinterpret_cast<const unsigned char*>(digits), 9), 0xCBF43926u);

    Image image(3, 2, 0xFF0000FFu);
    const std::string png = EncodePng(image);
    CHECK(png.compare(0, 8, std::string("\x89PNG\r\n\x1a\n", 8)) == 0);
    CHECK(png.find("IHDR") == 12);
    CHECK(png.find("IDAT") != std::string::npos);
    CHECK(png.compare(png.size() - 8, 4, "IEND") == 0);
}

static void TestFields() {
    // Setting values (lower case, used by scripts) and VDJScript names.
    for (TagField f : {TagField::Comment, TagField::User1, TagField::User2}) {
        TagField parsed = TagField::Comment;
        CHECK(ParseField(FieldPropertyName(f), parsed));
        CHECK(parsed == f);
        CHECK(NextField(NextField(NextField(f))) == f);
    }
    CHECK_EQ(std::string(FieldPropertyName(TagField::User1)), std::string("user1"));
    CHECK_EQ(std::string(FieldScriptName(TagField::User2)), std::string("user 2"));
    CHECK_EQ(std::string(FieldScriptName(TagField::Comment)), std::string("comment"));
    CHECK_EQ(std::string(FieldDisplayName(TagField::User1)), std::string("User 1"));
    TagField unchanged = TagField::User2;
    CHECK(!ParseField("", unchanged));
    CHECK(!ParseField("Comment", unchanged));  // case matters
    CHECK(!ParseField("user 1", unchanged));
    CHECK(unchanged == TagField::User2);
    CHECK_EQ(FieldIndex(TagField::Comment), 0);
    CHECK_EQ(FieldIndex(TagField::User2), 2);
}

static void TestQuoteScriptString() {
    std::string q;
    CHECK(QuoteScriptString("plain", q));
    CHECK_EQ(q, std::string("\"plain\""));
    CHECK(QuoteScriptString("it's", q));  // single quote inside double quotes
    CHECK_EQ(q, std::string("\"it's\""));
    CHECK(QuoteScriptString("say \"hi\"", q));
    CHECK_EQ(q, std::string("'say \"hi\"'"));
    CHECK(QuoteScriptString("", q));
    CHECK_EQ(q, std::string("\"\""));
    CHECK(QuoteScriptString(u8"Лірика #rock_n_roll", q));
    CHECK(!QuoteScriptString("it's \"both\"", q));
    CHECK(!QuoteScriptString("back`tick", q));
    CHECK(!QuoteScriptString("tab\there", q));
    CHECK(!QuoteScriptString(std::string("del\x7F"), q));
}

static void TestFieldValueHelpers() {
    CHECK(WordsEqual("#Pop", "#pOP"));
    CHECK(!WordsEqual(u8"#Лірика", u8"#лірика"));  // only ASCII folds
    CHECK(!WordsEqual("pop", "pops"));
    CHECK_EQ(SplitFieldValue("  #a   #b ", ' '), (std::vector<std::string>{"#a", "#b"}));
    CHECK(SplitFieldValue("   ", ' ').empty());
    CHECK_EQ(JoinFieldValue({"#a", "#b"}, ' '), std::string("#a #b"));
    CHECK_EQ(JoinFieldValue({"a", "b"}, ','), std::string("a, b"));
    bool added = false;
    CHECK_EQ(ToggleWord("#a #b", "#B", ' ', &added), std::string("#a"));
    CHECK(!added);
    CHECK_EQ(ToggleWord("", "#a", ' ', &added), std::string("#a"));
    CHECK(added);
    // Duplicates of the word are all removed.
    CHECK_EQ(ToggleWord("#a #x #a", "#a", ' '), std::string("#x"));
    // A tag is matched whole: "#pop" is not part of "#popcorn".
    CHECK(!FieldContainsWord("#popcorn", "#pop", ' '));
}

static void TestToggleInEveryField() {
    // The same walk works for Comment and User 2 (only the field name changes).
    for (TagField field : {TagField::Comment, TagField::User2}) {
        FakeHost host;
        host.property = FieldScriptName(field);
        host.selection = {"#rock", "free text"};
        std::vector<std::string> after;
        const ApplyResult r =
            ToggleWordOnSelection(host, field, MakeHashtag("Peak Time"), ' ', &after);
        CHECK(r.status == ApplyStatus::Ok);
        CHECK_EQ(after, (std::vector<std::string>{"#rock #Peak_Time", "free text #Peak_Time"}));
        CHECK(StateOf(after, MakeHashtag("Peak Time"), ' ') == WordState::On);
        // The walk leaves VirtualDJ as it found it.
        CHECK(host.sidelist.empty());
        CHECK_EQ(host.log.back(), std::string("browser_window 'songs'"));
    }

    // A failing read is a host error; nothing is written and the sidelist is
    // cleared again.
    FakeHost broken;
    broken.selection = {"#a"};
    broken.failReads = true;
    const ApplyResult r = ToggleWordOnSelection(broken, TagField::User1, "#a", ' ');
    CHECK(r.status == ApplyStatus::HostError);
    CHECK(broken.written.empty());
    CHECK(broken.sidelist.empty());

    // The sidelist count cannot be read: refuse (host error), touch nothing.
    class NoCount : public FakeHost {
    public:
        bool QueryNumber(const std::string&, double&) override { return false; }
    } noCount;
    noCount.selection = {"#a"};
    CHECK(ToggleWordOnSelection(noCount, TagField::User1, "#a", ' ').status ==
          ApplyStatus::HostError);
    CHECK(noCount.sidelist.empty());
}

static void TestStorage() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "tag-buttons-core-tests";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    const fs::path file = dir / kListFileName;

    // Missing file: empty list, nothing written.
    WordList list{{"stale"}};
    CHECK(!LoadWordList(file, list));
    CHECK(list.empty());
    CHECK(!fs::exists(file));

    // Round trip, non-ASCII included; no temporary file left behind.
    const WordList saved{{"hip-hop", "Peak,Time"}, {u8"Лірика:кінець", "A|B"}};
    CHECK(SaveWordList(file, saved));
    CHECK(!fs::exists(dir / "tag-buttons.txt.tmp"));
    WordList loaded;
    CHECK(LoadWordList(file, loaded));
    CHECK_EQ(loaded, saved);

    // A file written by a Windows editor: BOM and CRLF.
    {
        std::FILE* f = nullptr;
#if defined(_WIN32)
        _wfopen_s(&f, file.c_str(), L"wb");
#else
        f = std::fopen(file.c_str(), "wb");
#endif
        CHECK(f != nullptr);
        if (f) {
            const char text[] = "\xEF\xBB\xBF" "a\r\nb\r\n\r\n\r\nc\r\n";
            std::fwrite(text, 1, sizeof(text) - 1, f);
            std::fclose(f);
        }
    }
    CHECK(LoadWordList(file, loaded));
    CHECK_EQ(loaded, (WordList{{"a", "b"}, {"c"}}));

    // Saving replaces the existing file.
    CHECK(SaveWordList(file, WordList{{"x"}}));
    CHECK(LoadWordList(file, loaded));
    CHECK_EQ(loaded, (WordList{{"x"}}));

    // A folder that does not exist: save fails cleanly.
    CHECK(!SaveWordList(dir / "missing" / kListFileName, saved));
    fs::remove_all(dir, ec);
}

static void TestSkinDetails() {
    CHECK_EQ(EscapeXml(u8"a&b<c>\"d\"'e' Лірика"),
             std::string(u8"a&amp;b&lt;c&gt;&quot;d&quot;&apos;e&apos; Лірика"));
    CHECK_EQ(StateValue(WordState::Off), 0);
    CHECK_EQ(StateValue(WordState::Mixed), 1);
    CHECK_EQ(StateValue(WordState::On), 2);

    SkinOptions options;
    options.actionFor = [](UiCommand c, size_t i) {
        return "cmd " + std::to_string(static_cast<int>(c)) + " " + std::to_string(i);
    };
    const WordList list = ParseWordList("a\nb\nc\nd\ne\n\nf");
    options.settingsSlots = SettingsSlotCapacity(list);
    const Skin skin = BuildSkin(list, options);
    // Every word button reads its state variable (three variants each).
    for (size_t i = 0; i < CountWords(list); ++i) {
        for (int v = 0; v <= 2; ++v) {
            CHECK(skin.xml.find("var_equal &apos;" + StateVarName(i) + "&apos; " +
                                std::to_string(v)) != std::string::npos);
        }
    }
    // Settings slots read their label and kind variables; separators above
    // slot rows read theirs.
    for (int i = 0; i < options.settingsSlots; ++i) {
        CHECK(skin.xml.find("get_var '" + SlotLabelVarName(static_cast<size_t>(i)) +
                            "'") != std::string::npos);
    }
    CHECK(skin.xml.find("var_equal &apos;" + RowSeparatorVarName(1) + "&apos; 1") !=
          std::string::npos);
    // Group separators in the main view: one between the two groups, plus
    // the line under the header.
    size_t lines = 0;
    for (size_t at = skin.xml.find("height=\"1.5\""); at != std::string::npos;
         at = skin.xml.find("height=\"1.5\"", at + 1)) {
        ++lines;
    }
    CHECK(lines >= 2);
    // A selected slot is marked; group rows: a b c d | e | f.
    const auto slots = SettingsSlots(list, 4);
    CHECK_EQ(slots[4].label, std::string("> e <"));
    CHECK(slots[4].kind == SlotKind::Selected);
    CHECK_EQ(slots[8].label, std::string("f"));
    CHECK_EQ(SettingsGroupStarts(list), (std::vector<bool>{false, false, true}));
    CHECK(SettingsSlots(WordList{}, -1).empty());
    // No buttons: a hint instead of the grid.
    const Skin empty = BuildSkin(WordList{}, options);
    CHECK(empty.xml.find(Tr(Language::English, Text::NoButtons)) != std::string::npos);
    // The interface language is used for the texts.
    options.language = Language::Ukrainian;
    const Skin ukrainian = BuildSkin(list, options);
    CHECK(ukrainian.xml.find(EscapeXml(Tr(Language::Ukrainian, Text::DebugLog))) !=
          std::string::npos);
}

static void TestImage() {
    Image image(10, 6, 0x000000FFu);
    image.FillRoundRect(0, 0, 10, 6, 2, 0xFF0000FFu, 0x00FF00FFu);
    CHECK(image.At(5, 3) == 0xFF0000FFu);  // inside: fill
    CHECK(image.At(5, 0) == 0x00FF00FFu);  // top edge: border
    CHECK(image.At(0, 0) != 0xFF0000FFu);  // rounded corner: not fill
    // Painting outside the image is clipped, not a crash.
    image.FillRect(-5, -5, 100, 100, 0x0000FFFFu);
    CHECK(image.At(9, 5) == 0x0000FFFFu);
    image.Paint(-3, -3, 20, 20, 0xFFFFFFFFu, [](double, double) { return true; });
    CHECK(image.At(0, 0) == 0xFFFFFFFFu);
}

int main() {
    TestMoveWord();
    TestParseWordList();
    TestAddRemoveWord();
    TestToggleWord();
    TestToggleOnSelection();
    TestMakeHashtag();
    TestStrings();
    TestWindowMode();
    TestSkin();
    TestPng();
    TestFields();
    TestQuoteScriptString();
    TestFieldValueHelpers();
    TestToggleInEveryField();
    TestStorage();
    TestSkinDetails();
    TestImage();
    if (g_failures == 0) std::printf("All tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
