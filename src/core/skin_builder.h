// Builds the plugin window (VDJINTERFACE_SKIN) on the fly: the skin XML and
// the skin image, both generated from one layout.
//
// Both views are in one skin; the plugin switches between them, and updates
// button states and labels, through VirtualDJ variables (see the *VarName
// constants), so a press does not rebuild the window.
//   Main     - one toggle button per word, a separator line between groups,
//              and a status line.
//   Settings - "+", reload, the field and "Debug log" controls, tools for the
//              selected button, and a fixed grid of slots for the buttons.
// A window header (title, refresh, settings / back, pin, close) is shared.
//
// Buttons, separators and the background are drawn by VirtualDJ's skin
// engine (<off color=... shape="square">). The image is the window
// background plus, to its right, the sprites of the icons VirtualDJ has no
// system icon for. Labels are drawn by VirtualDJ through <text text="..."/>.
#pragma once

#include <functional>
#include <string>

#include "host.h"
#include "image.h"
#include "strings.h"
#include "track_editor.h"
#include "word_list.h"

namespace tagbuttons {

// Commands the skin buttons trigger; the plugin maps them to actions.
enum class UiCommand {
    ToggleWord,
    SelectWord,
    MoveLeft,
    MoveRight,
    NewGroup,
    DeleteSelected,
    OpenSettings,
    CloseSettings,
    AddWord,
    ReloadList,
    ScanSelection,
    DockWindow,
    CloseWindow,
    ToggleDebugLog,
    CycleField,
};

struct SkinOptions {
    Language language = Language::English;
    // '@$colorscheme': 0 Default, 1 Contrast, 2 Daylight, 3 Dark Mode.
    int colorScheme = 0;
    std::string status;
    // Settings view: number of slot cells to lay out (see SettingsSlots).
    int settingsSlots = 0;
    // Returns the VDJScript action for a command (index is the flat word index
    // for ToggleWord / SelectWord, otherwise 0).
    std::function<std::string(UiCommand, size_t)> actionFor;
};

struct Skin {
    std::string xml;
    Image image;  // window background and icon sprites
    int width = 0;
    int height = 0;
};

std::string EscapeXml(const std::string& text);

// Word state variables: 0 = off, 1 = mixed, 2 = on.
std::string StateVarName(size_t flatIndex);
constexpr const char* kStatusVarName = "tagbuttons_status";
int StateValue(WordState state);

// Settings view: a fixed grid of slots, each a word, the selected word or
// nothing.
enum class SlotKind { Hidden = 0, Word = 1, Selected = 2 };

struct SettingsSlot {
    SlotKind kind = SlotKind::Hidden;
    std::string label;
    int wordIndex = -1;  // flat word index for Word / Selected
};

// Grid cells row by row (kSlotColumns per row); every group starts on a new
// row, the rest of a group's last row stays Hidden.
constexpr int kSlotColumns = 4;
std::vector<SettingsSlot> SettingsSlots(const WordList& list, int selected);
// For each grid row: true if a new group starts there (row > 0), which shows
// the separator line above it.
std::vector<bool> SettingsGroupStarts(const WordList& list);
std::string RowSeparatorVarName(size_t row);
// Slot count to lay out for a list: the slots it needs plus spare room.
int SettingsSlotCapacity(const WordList& list);

std::string SlotKindVarName(size_t slot);
std::string SlotLabelVarName(size_t slot);
// 0 = main view, 1 = settings view (both views are in one skin).
constexpr const char* kViewVarName = "tagbuttons_view";
constexpr const char* kHasSelectionVarName = "tagbuttons_has_selection";
// Settings view check box "Debug log": 1 = on, 0 = off; the plugin sets 2 in
// the main view, which hides both.
constexpr const char* kDebugLogVarName = "tagbuttons_debug_log";
// Settings view field button: 0 Comment, 1 User 1, 2 User 2; the plugin sets
// 3 in the main view, which hides all three.
constexpr const char* kFieldVarName = "tagbuttons_field";
// Value of kFieldVarName for a field.
int FieldIndex(TagField field);

Skin BuildSkin(const WordList& list, const SkinOptions& options);

}  // namespace tagbuttons
