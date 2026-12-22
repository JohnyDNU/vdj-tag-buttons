// User interface strings in the languages VirtualDJ ships with, plus
// Ukrainian. Unknown languages fall back to English.
#pragma once

#include <string>
#include <vector>

namespace tagbuttons {

// Order matches the columns of the string table in strings.cpp.
enum class Language {
    English,
    Ukrainian,
    Russian,
    Spanish,
    French,
    Italian,
    German,
    Portuguese,
    Dutch,
    Greek,
    Arabic,
    Japanese,
    Chinese,  // simplified
};
constexpr int kLanguageCount = 13;

// Maps VirtualDJ's language setting value to a supported language.
Language LanguageFromSetting(const std::string& value);

enum class Text {
    RefreshTip,
    SettingsTip,
    NoButtons,
    WordTip,
    AddTip,
    ReloadTip,
    DoneTip,
    MoveLeft,
    MoveLeftTip,
    MoveRight,
    MoveRightTip,
    NewGroup,
    NewGroupTip,
    Delete,
    DeleteTip,
    SettingsHint,
    SlotTip,
    NewWordPrompt,
    TooManyButtons,     // {0} = maximum
    AddedButton,        // {0} = word
    CannotAddButton,    // {0} = word
    SidelistNotEmpty,
    NothingSelected,
    HostError,
    WordAdded,          // {0} = word, {1} = track count
    WordRemoved,        // {0} = word, {1} = track count
    TracksSkipped,      // {0} = count, appended to WordAdded / WordRemoved
    ReadTracks,         // {0} = count
    DockTip,
    CloseTip,
    DebugLog,
    DebugLogTip,
    FieldLabel,    // {0} = field name
    FieldComment,
    FieldTip,
    Count,  // number of entries, not a string
};

// Returns the string with {0}, {1}, ... replaced by `args`.
std::string Tr(Language language, Text text, const std::vector<std::string>& args = {});

}  // namespace tagbuttons
