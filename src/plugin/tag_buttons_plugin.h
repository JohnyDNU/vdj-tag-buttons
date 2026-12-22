// VirtualDJ 8 plugin class: VirtualDJ glue only, the logic is in src/core.
//
// Two variants from one source:
// - general plugin (TAGBUTTONS_DSP=0): IVdjPluginStartStop8. VirtualDJ asks
//   only for IVdjPluginBasic8, so OnStart / OnStop are never called; the
//   window is opened with the gear.
// - sound effect (TAGBUTTONS_DSP=1): IVdjPluginDsp8, audio passes through.
//   Switching it on / off calls OnStart / OnStop.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

// The SDK header has unused parameters in its default implementations.
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4100)
#endif
#if TAGBUTTONS_DSP
#include "vdjDsp8.h"
#else
#include "vdjPlugin8.h"
#endif
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include "core/host.h"
#include "core/skin_builder.h"
#include "core/storage.h"
#include "core/strings.h"
#include "core/track_editor.h"
#include "core/word_list.h"

namespace tagbuttons {

// Parameters must be declared in OnLoad, but the number of words changes at
// runtime, so a fixed pool of button parameters is declared up front.
constexpr int kMaxWords = 64;

enum ParamId : int {
    // Settings: VirtualDJ keeps them in the INI next to the plugin, under
    // [autoparams], as "<type> <name> <id>=<value>" ("Switch Debug log 0=1",
    // "String Tag field 1=user1"). Names and ids must not change after a
    // release, or saved values are lost.
    kParamDebugLog = 0,
    // "comment", "user1" or "user2" (used by scripts); anything else = comment.
    kParamField,
    kParamSettingsEnd,
    // Buttons (effect_button N in the skin); not saved by VirtualDJ.
    kParamOpenSettings = kParamSettingsEnd,
    kParamCloseSettings,
    kParamAddWord,
    kParamReloadList,
    kParamScanSelection,
    kParamMoveLeft,
    kParamMoveRight,
    kParamNewGroup,
    kParamDeleteSelected,
    kParamCloseWindow,
    kParamToggleDebugLog,
    kParamCycleField,
    kParamWordBase,
    kParamSelectBase = kParamWordBase + kMaxWords,
    kParamEnd = kParamSelectBase + kMaxWords,
};

#if TAGBUTTONS_DSP
using PluginBase = IVdjPluginDsp8;
#else
using PluginBase = IVdjPluginStartStop8;
#endif

class TagButtonsPlugin : public PluginBase, private IHost {
public:
    HRESULT VDJ_API OnLoad() override;
    HRESULT VDJ_API OnStart() override;
    HRESULT VDJ_API OnStop() override;
#if TAGBUTTONS_DSP
    HRESULT VDJ_API OnProcessSamples(float* buffer, int nb) override;
#endif
    HRESULT VDJ_API OnGetPluginInfo(TVdjPluginInfo8* info) override;
    HRESULT VDJ_API OnGetUserInterface(TVdjPluginInterface8* pluginInterface) override;
    HRESULT VDJ_API OnParameter(int id) override;
    ULONG VDJ_API Release() override;

private:
    // tests/plugin_tests.cpp calls the timer-driven functions.
    friend struct PluginTestAccess;

    // IHost
    bool Send(const std::string& script) override;
    bool QueryNumber(const std::string& script, double& result) override;
    bool QueryString(const std::string& script, std::string& result) override;

    // The plugin binary (.dll), or the .bundle on macOS.
    std::filesystem::path PluginPath() const;
    void LoadState();
    void SaveList();
    void AddWordFromDialog();
    void StartNewWordPolling();
    void StopNewWordPolling();
    // Returns true once a value was entered (and handled).
    bool PollNewWord();
    std::string DescribeResult(const std::string& word, const ApplyResult& result) const;
    static void PollTimerTick();
    static void WatchTimerTick();
    void RequestInterfaceRefresh();
    // While the window is open: re-reads the selection when the browsed
    // track changes.
    void StartSelectionWatch();
    void StopSelectionWatch();
    void WatchTick();
    bool QueryBrowsedPath(std::string& path);
    void ScanSelectionNow(const char* reason);
    // Sets the variables the skin reads.
    void PublishViewState();
    // Updates the variables, or rebuilds if the slot grid is too small.
    void SettingsChanged();
    std::string ActionFor(UiCommand command, size_t index) const;

    int buttonValues_[kParamEnd] = {};
    int debugLogSwitch_ = 0;           // kParamDebugLog
    char fieldValue_[16] = "comment";  // kParamField
    TagField CurrentField() const;
    void SetField(TagField field);
    void ApplyDebugLogSwitch();
    WordList list_;
    bool settingsView_ = false;
    int selected_ = -1;  // settings view: selected button (flat index)
    Language language_ = Language::English;
    int colorScheme_ = -1;  // '@$colorscheme'; -1 = unknown
    // The next watch tick reads the selection.
    bool scanOnOpen_ = false;
    // The next OnGetUserInterface is a rebuild, not the user opening it.
    bool selfRefresh_ = false;
    bool windowSeenOpen_ = false;
    int windowClosedTicks_ = 0;
    bool WindowStillOpen();
    void SwitchOff();
    int colorSchemeTicks_ = 0;
    bool QueryColorScheme(int& scheme);
    int slotCapacity_ = 0;  // settings view: slot cells in the current skin
    bool mainLayoutStale_ = false;  // list changed since the skin was built
    std::string watchedPath_;   // browsed track the current states belong to
    std::string status_;
    // Field values of the selected tracks (last scan or edit).
    std::vector<std::string> selectionValues_;
    std::filesystem::path directory_;
    // Must stay alive while VirtualDJ reads them.
    std::string skinXml_;
    std::string skinPng_;
};

}  // namespace tagbuttons
