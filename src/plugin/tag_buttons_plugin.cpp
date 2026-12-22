#include "tag_buttons_plugin.h"

#include <cstdio>
#include <cstring>
#include <vector>

#include "core/field_value.h"
#include "core/track_editor.h"
#include "plugin/debug_log.h"

#if defined(VDJ_WIN)
#include <windows.h>
#endif

namespace tagbuttons {

// Tags are written as "#word" and separated by a space ("#rock #pop").
constexpr char kTagSeparator = ' ';

namespace {

constexpr const char* kNewWordVariable = "$tagbuttons_new_word";
// Name VirtualDJ's effect verbs use for the plugin: its file name.
#if TAGBUTTONS_DSP
constexpr const char* kPluginScriptName = "TagButtonsFx";
#else
constexpr const char* kPluginScriptName = "TagButtons";
#endif
constexpr int kStringBufferSize = 4096;

}  // namespace

// Short English name of a button parameter (shown by VirtualDJ under the
// tooltip and in its mapping lists).
static std::string ParamName(int id) {
    if (id >= kParamWordBase && id < kParamWordBase + kMaxWords) {
        return "Tag " + std::to_string(id - kParamWordBase + 1);
    }
    if (id >= kParamSelectBase && id < kParamSelectBase + kMaxWords) {
        return "Select " + std::to_string(id - kParamSelectBase + 1);
    }
    switch (id) {
        case kParamOpenSettings: return "Settings";
        case kParamCloseSettings: return "Done";
        case kParamAddWord: return "Add tag";
        case kParamReloadList: return "Reload list";
        case kParamScanSelection: return "Refresh";
        case kParamMoveLeft: return "Move left";
        case kParamMoveRight: return "Move right";
        case kParamNewGroup: return "New group";
        case kParamDeleteSelected: return "Delete";
        case kParamCloseWindow: return "Close";
        case kParamToggleDebugLog: return "Toggle log";
        case kParamCycleField: return "Next field";
        default: return "Button " + std::to_string(id);
    }
}

// --------------------------------------------------------------------------
// Lifecycle

HRESULT VDJ_API TagButtonsPlugin::OnLoad() {
    // Every UI action is a button parameter. VirtualDJ shows a parameter's
    // name as a second tooltip line, so each has a short English name.
    char name[64];
    for (int id = kParamOpenSettings; id < kParamEnd; ++id) {
        std::snprintf(name, sizeof(name), "%s", ParamName(id).c_str());
        DeclareParameterButton(&buttonValues_[id], id, name, name);
    }
    // VirtualDJ writes the saved values during these calls; no OnParameter
    // follows.
    DeclareParameterSwitch(&debugLogSwitch_, kParamDebugLog, "Debug log", "Log", false);
    DeclareParameterString(fieldValue_, kParamField, "Tag field", "Field",
                           static_cast<int>(sizeof(fieldValue_)));
    DebugLog("OnLoad: field parameter '%s'", fieldValue_);
    ApplyDebugLogSwitch();
    LoadState();
    DebugLog("OnLoad: directory=%s words=%zu", directory_.u8string().c_str(), CountWords(list_));
    return S_OK;
}

HRESULT VDJ_API TagButtonsPlugin::OnStart() {
    // Sound effect only: VirtualDJ never calls OnStart / OnStop for the
    // general plugin.
    const HRESULT hr = SendCommand("effect_show_gui on");
    DebugLog("OnStart: effect_show_gui on -> 0x%08lx", static_cast<unsigned long>(hr));
    return S_OK;
}

HRESULT VDJ_API TagButtonsPlugin::OnStop() {
    const HRESULT hr = SendCommand("effect_show_gui off");
    DebugLog("OnStop: effect_show_gui off -> 0x%08lx", static_cast<unsigned long>(hr));
    return S_OK;
}

#if TAGBUTTONS_DSP
HRESULT VDJ_API TagButtonsPlugin::OnProcessSamples(float* /*buffer*/, int /*nb*/) {
    return S_OK;
}
#endif

HRESULT VDJ_API TagButtonsPlugin::OnGetPluginInfo(TVdjPluginInfo8* info) {
#if TAGBUTTONS_DSP
    info->PluginName = "Tag Buttons FX";
#else
    info->PluginName = "Tag Buttons";
#endif
    info->Author = "Ivan Volkov";
    info->Description = "Toggle #tags in a field of the selected tracks";
    info->Version = TAGBUTTONS_VERSION;
    info->Flags = 0;
    info->Bitmap = nullptr;
    return S_OK;
}

ULONG VDJ_API TagButtonsPlugin::Release() {
    StopNewWordPolling();
    StopSelectionWatch();
    delete this;
    return 0;
}

// --------------------------------------------------------------------------
// User interface

HRESULT VDJ_API TagButtonsPlugin::OnGetUserInterface(TVdjPluginInterface8* pluginInterface) {
    // Called every time the window is shown. A call not caused by
    // RequestInterfaceRefresh is the user opening the window.
    const bool opened = !selfRefresh_;
    selfRefresh_ = false;
    if (opened) scanOnOpen_ = true;
    windowSeenOpen_ = false;
    windowClosedTicks_ = 0;
    DebugLog("OnGetUserInterface: %s", opened ? "window opened" : "rebuild");
    // Returns the English name of the interface language, e.g. "Russian".
    std::string languageSetting;
    if (QueryString("setting 'language'", languageSetting)) {
        language_ = LanguageFromSetting(languageSetting);
    }
    QueryColorScheme(colorScheme_);
    DebugLog("Colour scheme: %d", colorScheme_);
    SkinOptions options;
    options.colorScheme = colorScheme_ < 0 ? 0 : colorScheme_;
    options.language = language_;
    options.status = status_;
    if (selected_ >= static_cast<int>(CountWords(list_))) selected_ = -1;
    slotCapacity_ = (std::min)(SettingsSlotCapacity(list_), kMaxWords);
    options.settingsSlots = slotCapacity_;
    mainLayoutStale_ = false;
    options.actionFor = [this](UiCommand command, size_t index) { return ActionFor(command, index); };
    const Skin skin = BuildSkin(list_, options);
    skinXml_ = skin.xml;
    PublishViewState();
    StartSelectionWatch();
    skinPng_ = EncodePng(skin.image);

    pluginInterface->Type = VDJINTERFACE_SKIN;
    pluginInterface->Xml = skinXml_.c_str();
    pluginInterface->ImageBuffer = skinPng_.data();
    pluginInterface->ImageSize = static_cast<int>(skinPng_.size());
    DebugLog("OnGetUserInterface: settingsView=%d xml=%zu bytes png=%dx%d %zu bytes",
             settingsView_ ? 1 : 0, skinXml_.size(), skin.image.width, skin.image.height,
             skinPng_.size());
    DebugDump("tag-buttons-debug-skin.xml", skinXml_);
    DebugDump("tag-buttons-debug-skin.png", skinPng_);
    return S_OK;
}

std::string TagButtonsPlugin::ActionFor(UiCommand command, size_t index) const {
    int id = 0;
    switch (command) {
        // VirtualDJ's own verb, as in the SDK skin example.
        case UiCommand::DockWindow: return "effect_dock_gui";
        case UiCommand::OpenSettings: id = kParamOpenSettings; break;
        case UiCommand::CloseSettings: id = kParamCloseSettings; break;
        case UiCommand::AddWord: id = kParamAddWord; break;
        case UiCommand::ReloadList: id = kParamReloadList; break;
        case UiCommand::ScanSelection: id = kParamScanSelection; break;
        case UiCommand::ToggleWord: id = kParamWordBase + static_cast<int>(index); break;
        case UiCommand::SelectWord: id = kParamSelectBase + static_cast<int>(index); break;
        case UiCommand::MoveLeft: id = kParamMoveLeft; break;
        case UiCommand::MoveRight: id = kParamMoveRight; break;
        case UiCommand::NewGroup: id = kParamNewGroup; break;
        case UiCommand::DeleteSelected: id = kParamDeleteSelected; break;
        case UiCommand::CloseWindow: id = kParamCloseWindow; break;
        case UiCommand::ToggleDebugLog: id = kParamToggleDebugLog; break;
        case UiCommand::CycleField: id = kParamCycleField; break;
    }
    // effect_button counts button parameters only (1-based), not ids.
    return "effect_button " + std::to_string(id - kParamOpenSettings + 1);
}

HRESULT VDJ_API TagButtonsPlugin::OnParameter(int id) {
    if (id == kParamDebugLog) {
        ApplyDebugLogSwitch();
        PublishViewState();
        return S_OK;
    }
    if (id == kParamField) {
        // Changed by a script.
        SetField(CurrentField());
        return S_OK;
    }
    if (id < kParamOpenSettings || id >= kParamEnd) return S_OK;
    DebugLog("OnParameter: id=%d value=%d", id, buttonValues_[id]);
    // Reported on press (1) and on release (0).
    if (buttonValues_[id] == 0) return S_OK;

    if (id >= kParamWordBase && id < kParamWordBase + kMaxWords) {
        const std::string* word = WordAt(list_, static_cast<size_t>(id - kParamWordBase));
        if (word) {
            std::vector<std::string> after;
            const ApplyResult result = ToggleWordOnSelection(
                *this, CurrentField(), MakeHashtag(*word), kTagSeparator, &after);
            if (result.status == ApplyStatus::Ok) selectionValues_ = after;
            QueryBrowsedPath(watchedPath_);
            DebugLog("Toggle '%s': status=%d changed=%d skipped=%d", word->c_str(),
                     static_cast<int>(result.status), result.tracksChanged, result.tracksSkipped);
            status_ = DescribeResult(*word, result);
            PublishViewState();
        }
        return S_OK;
    }
    if (id >= kParamSelectBase && id < kParamSelectBase + kMaxWords) {
        const auto slots = SettingsSlots(list_, selected_);
        const size_t slot = static_cast<size_t>(id - kParamSelectBase);
        if (slot < slots.size() && slots[slot].wordIndex >= 0) {
            const int index = slots[slot].wordIndex;
            selected_ = selected_ == index ? -1 : index;
            SettingsChanged();
        }
        return S_OK;
    }

    switch (id) {
        case kParamCloseWindow:
            SwitchOff();
            return S_OK;
        case kParamCycleField:
            SetField(NextField(CurrentField()));
            return S_OK;
        case kParamToggleDebugLog:
            // VirtualDJ saves the value the plugin sets.
            debugLogSwitch_ = debugLogSwitch_ ? 0 : 1;
            ApplyDebugLogSwitch();
            PublishViewState();
            return S_OK;
        case kParamMoveLeft:
        case kParamMoveRight:
        case kParamNewGroup:
        case kParamDeleteSelected: {
            if (selected_ < 0) break;
            size_t index = static_cast<size_t>(selected_);
            bool changed = false;
            if (id == kParamDeleteSelected) {
                changed = RemoveWordAt(list_, index);
                selected_ = -1;
            } else if (id == kParamNewGroup) {
                changed = MoveWordToNewGroup(list_, index);
                selected_ = static_cast<int>(index);
            } else {
                changed = MoveWord(list_, index, id == kParamMoveLeft ? -1 : 1);
                selected_ = static_cast<int>(index);
            }
            if (changed) SaveList();
            SettingsChanged();
            break;
        }
        case kParamOpenSettings:
            selected_ = -1;
            settingsView_ = true;
            PublishViewState();
            break;
        case kParamCloseSettings:
            settingsView_ = false;
            if (mainLayoutStale_) {
                RequestInterfaceRefresh();
            } else {
                PublishViewState();
            }
            break;
        case kParamScanSelection:
            ScanSelectionNow("button");
            break;
        case kParamAddWord:
            AddWordFromDialog();
            break;
        case kParamReloadList:
            LoadState();
            mainLayoutStale_ = true;
            selected_ = -1;
            SettingsChanged();
            break;
        default:
            break;
    }
    return S_OK;
}

void TagButtonsPlugin::AddWordFromDialog() {
    // A skin has no text input (<edit> is a browser search box only), so
    // VirtualDJ's variable dialog is used. set_var_dialog returns at once;
    // the value is picked up by polling the variable.
    Send(std::string("set_var ") + kNewWordVariable + " ''");
    std::string prompt;
    if (!QuoteScriptString(Tr(language_, Text::NewWordPrompt), prompt)) prompt = "''";
    Send(std::string("set_var_dialog ") + kNewWordVariable + " " + prompt);
    StartNewWordPolling();
}

bool TagButtonsPlugin::PollNewWord() {
    std::string word;
    if (!QueryString(std::string("get_var ") + kNewWordVariable, word)) return false;
    word = Trim(word);
    if (word.empty() || word == "0") return false;  // still open, or cancelled
    Send(std::string("set_var ") + kNewWordVariable + " ''");

    if (CountWords(list_) >= static_cast<size_t>(kMaxWords)) {
        status_ = Tr(language_, Text::TooManyButtons, {std::to_string(kMaxWords)});
    } else if (selected_ >= 0 ? AddWordAfter(list_, static_cast<size_t>(selected_), word)
                              : AddWord(list_, word)) {
        if (selected_ >= 0) ++selected_;
        SaveList();
        status_ = Tr(language_, Text::AddedButton, {word});
    } else {
        status_ = Tr(language_, Text::CannotAddButton, {word});
    }
    DebugLog("PollNewWord: '%s' -> %s", word.c_str(), status_.c_str());
    SettingsChanged();
    return true;
}

namespace {
// Timers carry no user data, so the plugin is kept here.
TagButtonsPlugin* g_pollingPlugin = nullptr;
int g_pollTicksLeft = 0;
TagButtonsPlugin* g_watchPlugin = nullptr;
constexpr int kPollIntervalMs = 250;
constexpr int kPollTicks = 120 * 1000 / kPollIntervalMs;  // give up after 2 minutes
constexpr int kWatchIntervalMs = 150;

// Periodic timers of the calling thread (VirtualDJ's UI thread), so host
// callbacks run on the same thread as button presses.
#if defined(VDJ_WIN)
using Timer = UINT_PTR;

template <void (*Tick)()>
void CALLBACK TimerProc(HWND, UINT, UINT_PTR, DWORD) { Tick(); }

template <void (*Tick)()>
Timer StartTimer(int intervalMs) {
    return SetTimer(nullptr, 0, static_cast<UINT>(intervalMs), &TimerProc<Tick>);
}

void StopTimer(Timer& timer) {
    if (timer) KillTimer(nullptr, timer);
    timer = 0;
}
#else
using Timer = CFRunLoopTimerRef;

template <void (*Tick)()>
void TimerProc(CFRunLoopTimerRef, void*) { Tick(); }

template <void (*Tick)()>
Timer StartTimer(int intervalMs) {
    const CFTimeInterval interval = intervalMs / 1000.0;
    Timer timer = CFRunLoopTimerCreate(kCFAllocatorDefault, CFAbsoluteTimeGetCurrent() + interval,
                                       interval, 0, 0, &TimerProc<Tick>, nullptr);
    if (timer) CFRunLoopAddTimer(CFRunLoopGetCurrent(), timer, kCFRunLoopCommonModes);
    return timer;
}

void StopTimer(Timer& timer) {
    if (!timer) return;
    CFRunLoopTimerInvalidate(timer);
    CFRelease(timer);
    timer = nullptr;
}
#endif

Timer g_pollTimer{};
Timer g_watchTimer{};
}  // namespace

void TagButtonsPlugin::PollTimerTick() {
    TagButtonsPlugin* plugin = g_pollingPlugin;
    if (!plugin || --g_pollTicksLeft <= 0 || plugin->PollNewWord()) {
        if (plugin) plugin->StopNewWordPolling();
    }
}

void TagButtonsPlugin::StartNewWordPolling() {
    StopNewWordPolling();
    g_pollingPlugin = this;
    g_pollTicksLeft = kPollTicks;
    g_pollTimer = StartTimer<&TagButtonsPlugin::PollTimerTick>(kPollIntervalMs);
    DebugLog("StartNewWordPolling: timer=%d", g_pollTimer ? 1 : 0);
}

void TagButtonsPlugin::StopNewWordPolling() {
    if (g_pollingPlugin != this) return;
    StopTimer(g_pollTimer);
    g_pollingPlugin = nullptr;
}

void TagButtonsPlugin::WatchTimerTick() {
    if (g_watchPlugin) g_watchPlugin->WatchTick();
}

void TagButtonsPlugin::StartSelectionWatch() {
    if (g_watchPlugin == this && g_watchTimer) return;
    if (g_watchPlugin) g_watchPlugin->StopSelectionWatch();
    g_watchPlugin = this;
    QueryBrowsedPath(watchedPath_);
    g_watchTimer = StartTimer<&TagButtonsPlugin::WatchTimerTick>(kWatchIntervalMs);
    DebugLog("StartSelectionWatch: timer=%d", g_watchTimer ? 1 : 0);
}

void TagButtonsPlugin::StopSelectionWatch() {
    if (g_watchPlugin != this) return;
    StopTimer(g_watchTimer);
    g_watchPlugin = nullptr;
    DebugLog("StopSelectionWatch");
}

std::string TagButtonsPlugin::DescribeResult(const std::string& word, const ApplyResult& result) const {
    switch (result.status) {
        case ApplyStatus::SidelistNotEmpty:
            return Tr(language_, Text::SidelistNotEmpty);
        case ApplyStatus::NothingSelected:
            return Tr(language_, Text::NothingSelected);
        case ApplyStatus::HostError:
            return Tr(language_, Text::HostError);
        case ApplyStatus::Ok:
            break;
    }
    const bool nowOn = !selectionValues_.empty() &&
                       StateOf(selectionValues_, MakeHashtag(word), kTagSeparator) == WordState::On;
    std::string text = Tr(language_, nowOn ? Text::WordAdded : Text::WordRemoved,
                          {word, std::to_string(result.tracksChanged)});
    if (result.tracksSkipped > 0) {
        text += Tr(language_, Text::TracksSkipped, {std::to_string(result.tracksSkipped)});
    }
    return text + ".";
}

void TagButtonsPlugin::ScanSelectionNow(const char* reason) {
    DebugLog("ScanSelection (%s)", reason);
    std::vector<std::string> values;
    const ApplyResult result = ScanSelection(*this, CurrentField(), values);
    if (result.status == ApplyStatus::Ok) {
        selectionValues_ = values;
        status_ = Tr(language_, Text::ReadTracks, {std::to_string(values.size())});
    } else {
        selectionValues_.clear();
        status_ = DescribeResult("", result);
    }
    // The walk moves the browser; that is not a user change.
    QueryBrowsedPath(watchedPath_);
    PublishViewState();
}

bool TagButtonsPlugin::QueryBrowsedPath(std::string& path) {
    // Not logged: polled.
    std::vector<char> buffer(kStringBufferSize, '\0');
    const HRESULT hr = GetStringInfo("get_browsed_filepath", buffer.data(),
                                     static_cast<int>(buffer.size()));
    if (hr != S_OK && hr != S_FALSE) return false;
    buffer.back() = '\0';
    path = buffer.data();
    return true;
}

void TagButtonsPlugin::SwitchOff() {
    // Close button. Closing only the window would leave the plugin on, and
    // the next press in the effects list would switch it off instead of
    // opening it. The general plugin gets no OnStop, so the window is
    // closed here too.
    const std::string active = std::string("effect_active '") + kPluginScriptName + "' off";
    const HRESULT off = SendCommand(active.c_str());
    const HRESULT gui = SendCommand("effect_show_gui off");
    DebugLog("Close: %s -> 0x%08lx, effect_show_gui off -> 0x%08lx", active.c_str(),
             static_cast<unsigned long>(off), static_cast<unsigned long>(gui));
}

bool TagButtonsPlugin::WindowStillOpen() {
    // VirtualDJ does not report the window closing; "effect_show_gui
    // '<name>'" reflects it. Closed = seen open since the last build, then
    // closed on two ticks in a row. A failed query counts as open.
    const std::string query = std::string("effect_show_gui '") + kPluginScriptName + "'";
    double value = 0;
    if (GetInfo(query.c_str(), &value) != S_OK) return true;
    if (value > 0) {
        windowSeenOpen_ = true;
        windowClosedTicks_ = 0;
        return true;
    }
    if (!windowSeenOpen_) return true;
    return ++windowClosedTicks_ < 2;
}

bool TagButtonsPlugin::QueryColorScheme(int& scheme) {
    // Not logged: polled. Set by the default skins (2 = Daylight).
    double value = 0;
    if (GetInfo("get_var '@$colorscheme'", &value) != S_OK) return false;
    scheme = static_cast<int>(value);
    return true;
}

void TagButtonsPlugin::WatchTick() {
    if (!WindowStillOpen()) {
        DebugLog("Window closed: selection watch stops");
        StopSelectionWatch();
        return;
    }
    // About once a second.
    if (++colorSchemeTicks_ >= 7) {
        colorSchemeTicks_ = 0;
        int scheme = colorScheme_;
        if (QueryColorScheme(scheme) && scheme != colorScheme_) {
            DebugLog("Colour scheme changed: %d -> %d", colorScheme_, scheme);
            colorScheme_ = scheme;
            RequestInterfaceRefresh();
            return;
        }
    }
    if (settingsView_) return;
    if (scanOnOpen_) {
        scanOnOpen_ = false;
        ScanSelectionNow("window opened");
        return;
    }
    std::string path;
    if (!QueryBrowsedPath(path) || path == watchedPath_) return;
    if (path.empty()) {
        watchedPath_ = path;
        return;
    }
    ScanSelectionNow("browsed track changed");
}

void TagButtonsPlugin::SettingsChanged() {
    if (!settingsView_) {
        RequestInterfaceRefresh();
        return;
    }
    if (selected_ >= static_cast<int>(CountWords(list_))) selected_ = -1;
    if (static_cast<int>(SettingsSlots(list_, -1).size()) > slotCapacity_) {
        RequestInterfaceRefresh();
    } else {
        PublishViewState();
    }
}

void TagButtonsPlugin::PublishViewState() {
    // Rebuilding the window makes it jump, so presses only set variables.
    // Elements of the hidden view get a value none of their variants uses.
    Send(std::string("set_var '") + kViewVarName + "' " + (settingsView_ ? "1" : "0"));
    const size_t words = CountWords(list_);
    for (size_t i = 0; i < words; ++i) {
        int value = -1;
        if (!settingsView_) {
            value = 0;
            if (!selectionValues_.empty()) {
                value = StateValue(StateOf(selectionValues_, MakeHashtag(*WordAt(list_, i)),
                                           kTagSeparator));
            }
        }
        Send("set_var '" + StateVarName(i) + "' " + std::to_string(value));
    }
    std::string quoted;
    if (!QuoteScriptString(status_, quoted)) quoted = "''";
    Send(std::string("set_var '") + kStatusVarName + "' " + quoted);
    // 2 hides the tools (1) and the hint (0).
    const char* hasSelection = !settingsView_ ? "2" : selected_ >= 0 ? "1" : "0";
    Send(std::string("set_var '") + kHasSelectionVarName + "' " + hasSelection);
    const char* debugLog = !settingsView_ ? "2" : debugLogSwitch_ ? "1" : "0";
    Send(std::string("set_var '") + kDebugLogVarName + "' " + debugLog);
    const int field = !settingsView_ ? 3 : FieldIndex(CurrentField());
    Send(std::string("set_var '") + kFieldVarName + "' " + std::to_string(field));
    const auto slots = SettingsSlots(list_, selected_);
    for (int i = 0; i < slotCapacity_; ++i) {
        const size_t slot = static_cast<size_t>(i);
        const bool used = settingsView_ && slot < slots.size();
        const int kind = used ? static_cast<int>(slots[slot].kind) : 0;
        if (!used || !QuoteScriptString(slots[slot].label, quoted)) quoted = "''";
        Send("set_var '" + SlotKindVarName(slot) + "' " + std::to_string(kind));
        Send("set_var '" + SlotLabelVarName(slot) + "' " + quoted);
    }
    const auto starts = SettingsGroupStarts(list_);
    for (int row = 1; row * kSlotColumns < slotCapacity_; ++row) {
        const size_t r = static_cast<size_t>(row);
        const bool line = settingsView_ && r < starts.size() && starts[r];
        Send("set_var '" + RowSeparatorVarName(r) + "' " + (line ? "1" : "0"));
    }
}

void TagButtonsPlugin::RequestInterfaceRefresh() {
    // OnGetUserInterface runs each time the window is shown.
    selfRefresh_ = true;
    const HRESULT off = SendCommand("effect_show_gui off");
    const HRESULT on = SendCommand("effect_show_gui on");
    if (on != S_OK) selfRefresh_ = false;
    DebugLog("RequestInterfaceRefresh: off -> 0x%08lx, on -> 0x%08lx",
             static_cast<unsigned long>(off), static_cast<unsigned long>(on));
}

// --------------------------------------------------------------------------
// State

std::filesystem::path TagButtonsPlugin::PluginPath() const {
#if defined(VDJ_WIN)
    std::vector<wchar_t> buffer(32768);
    const DWORD length = GetModuleFileNameW(static_cast<HMODULE>(hInstance), buffer.data(),
                                            static_cast<DWORD>(buffer.size()));
    if (length == 0 || length >= buffer.size()) return {};
    return std::filesystem::path(std::wstring(buffer.data(), length));
#elif defined(VDJ_MAC)
    // hInstance is the plugin's CFBundleRef: the .bundle; files go next to it.
    CFURLRef url = CFBundleCopyBundleURL(static_cast<CFBundleRef>(hInstance));
    if (!url) return {};
    char path[4096];
    const bool ok = CFURLGetFileSystemRepresentation(url, true, reinterpret_cast<UInt8*>(path), sizeof(path));
    CFRelease(url);
    if (!ok) return {};
    return std::filesystem::path(path);
#else
    return {};
#endif
}

void TagButtonsPlugin::LoadState() {
    directory_ = PluginPath().parent_path();
    LoadWordList(directory_ / kListFileName, list_);
}

TagField TagButtonsPlugin::CurrentField() const {
    const std::string value(fieldValue_, strnlen(fieldValue_, sizeof(fieldValue_)));
    TagField field = TagField::Comment;
    ParseField(value, field);
    return field;
}

void TagButtonsPlugin::SetField(TagField field) {
    std::snprintf(fieldValue_, sizeof(fieldValue_), "%s", FieldPropertyName(field));
    DebugLog("Field: %s", FieldDisplayName(field));
    // The button states belong to the old field.
    selectionValues_.clear();
    status_.clear();
    scanOnOpen_ = true;
    PublishViewState();
}

void TagButtonsPlugin::ApplyDebugLogSwitch() {
    const bool on = debugLogSwitch_ != 0;
    if (on == DebugLogEnabled()) return;
    if (on) {
        SetDebugLogEnabled(true);
        DebugLog("Debug log on (Tag Buttons %s)", kPluginScriptName);
    } else {
        DebugLog("Debug log off");
        SetDebugLogEnabled(false);
    }
}

void TagButtonsPlugin::SaveList() {
    mainLayoutStale_ = true;
    if (!directory_.empty()) SaveWordList(directory_ / kListFileName, list_);
}

// --------------------------------------------------------------------------
// IHost over the VirtualDJ callbacks

bool TagButtonsPlugin::Send(const std::string& script) {
    const HRESULT hr = SendCommand(script.c_str());
    DebugLog("  Send %s -> 0x%08lx", script.c_str(), static_cast<unsigned long>(hr));
    return hr == S_OK;
}

bool TagButtonsPlugin::QueryNumber(const std::string& script, double& result) {
    const HRESULT hr = GetInfo(script.c_str(), &result);
    DebugLog("  QueryNumber %s -> 0x%08lx value=%g", script.c_str(), static_cast<unsigned long>(hr),
             result);
    return hr == S_OK;
}

bool TagButtonsPlugin::QueryString(const std::string& script, std::string& result) {
    std::vector<char> buffer(kStringBufferSize, '\0');
    const HRESULT hr = GetStringInfo(script.c_str(), buffer.data(), static_cast<int>(buffer.size()));
    // S_FALSE: an empty value (e.g. get_var on an empty variable).
    if (hr == S_FALSE) {
        buffer.back() = '\0';
        result = buffer.data();
        DebugLog("  QueryString %s -> S_FALSE '%s'", script.c_str(), result.c_str());
        return true;
    }
    if (hr != S_OK) {
        DebugLog("  QueryString %s -> 0x%08lx", script.c_str(), static_cast<unsigned long>(hr));
        return false;
    }
    buffer.back() = '\0';
    result = buffer.data();
    DebugLog("  QueryString %s -> '%s'", script.c_str(), result.c_str());
    return true;
}

}  // namespace tagbuttons

// --------------------------------------------------------------------------
// DLL entry point

namespace {

bool SameGuid(const GUID& a, const GUID& b) {
    return std::memcmp(&a, &b, sizeof(GUID)) == 0;
}

bool IsSupportedInterface(const GUID& riid) {
#if TAGBUTTONS_DSP
    return SameGuid(riid, IID_IVdjPluginDsp8);
#else
    // IVdjPluginStartStop8 extends IVdjPlugin8, so one object serves both.
    return SameGuid(riid, IID_IVdjPluginStartStop8) || SameGuid(riid, IID_IVdjPluginBasic8);
#endif
}

}  // namespace

HRESULT VDJ_API DllGetClassObject(const GUID& rclsid, const GUID& riid, void** ppObject) {
    const bool supported = SameGuid(rclsid, CLSID_VdjPlugin8) && IsSupportedInterface(riid);
    tagbuttons::DebugLog("DllGetClassObject: riid=%08lx supported=%d",
                         static_cast<unsigned long>(riid.Data1), supported ? 1 : 0);
    if (!supported) return CLASS_E_CLASSNOTAVAILABLE;
    *ppObject = new tagbuttons::TagButtonsPlugin();
    return NO_ERROR;
}
