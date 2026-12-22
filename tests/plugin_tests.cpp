// Tests for the plugin class: the real TagButtonsPlugin driven through the
// SDK's callback interface (IVdjCallbacks8) by a fake VirtualDJ that keeps a
// browser selection, a sidelist and the skin variables. Built once per
// variant (TAGBUTTONS_DSP = 0 general plugin, 1 sound effect).
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "plugin/debug_log.h"
#include "plugin/tag_buttons_plugin.h"

#include <windows.h>

HRESULT VDJ_API DllGetClassObject(const GUID& rclsid, const GUID& riid, void** ppObject);

using namespace tagbuttons;

namespace tagbuttons {
// Reaches the parts VirtualDJ drives through timers (see the header).
struct PluginTestAccess {
    static void Tick(TagButtonsPlugin& p) { p.WatchTick(); }
    static bool WindowStillOpen(TagButtonsPlugin& p) { return p.WindowStillOpen(); }
    static bool PollNewWord(TagButtonsPlugin& p) { return p.PollNewWord(); }
};
}  // namespace tagbuttons

static int g_failures = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
            ++g_failures;                                                    \
        }                                                                    \
    } while (0)

#if TAGBUTTONS_DSP
constexpr const char* kName = "TagButtonsFx";
#else
constexpr const char* kName = "TagButtons";
#endif

// --------------------------------------------------------------------------
// Fake VirtualDJ

static std::string Unquote(std::string v) {
    if (v.size() >= 2 && (v[0] == '\'' || v[0] == '"') && v.back() == v[0]) {
        return v.substr(1, v.size() - 2);
    }
    return v;
}

struct FakeVdj : IVdjCallbacks8 {
    struct Param {
        void* ptr;
        int type;
        int id;
        std::string name;
        float defaultValue;
    };
    std::vector<Param> params;
    std::vector<std::string> commands;
    std::map<std::string, std::string> vars;
    // Values VirtualDJ restores from the INI while a parameter is declared.
    int savedDebugLog = 0;
    std::string savedField;

    // Browser: field values of the selected tracks, the sidelist and the
    // row the browser cursor is on.
    std::vector<std::string> selection;
    std::vector<std::string> sidelist;
    std::vector<std::string> written;
    bool sideviewShowsSidelist = false;
    size_t cursor = 0;
    std::string field = "comment";  // VDJScript name of the field to serve
    int fieldReads = 0;

    std::string browsedPath = "C:\\Music\\a.mp3";
    std::string language = "English";
    double colorScheme = 0;
    double windowOpen = 1;

    bool Sent(const std::string& command) const {
        for (const std::string& c : commands) {
            if (c == command) return true;
        }
        return false;
    }
    size_t IndexOf(const std::string& command) const {
        for (size_t i = 0; i < commands.size(); ++i) {
            if (commands[i] == command) return i;
        }
        return std::string::npos;
    }
    const Param* Find(const std::string& name) const {
        for (const Param& p : params) {
            if (p.name == name) return &p;
        }
        return nullptr;
    }
    // Number of a button among the declared buttons (effect_button N).
    int ButtonNumber(const std::string& name) const {
        int n = 0;
        for (const Param& p : params) {
            if (p.type != VDJPARAM_BUTTON) continue;
            ++n;
            if (p.name == name) return n;
        }
        return -1;
    }

    HRESULT SendCommand(const char* command) override {
        const std::string c = command;
        commands.push_back(c);
        if (c == "sideview sidelist") {
            sideviewShowsSidelist = true;
        } else if (c == "sidelist_add") {
            sidelist.insert(sidelist.end(), selection.begin(), selection.end());
        } else if (c == "sidelist_clear") {
            sidelist.clear();
        } else if (c == "browser_scroll 'top'") {
            cursor = 0;
        } else if (c == "browser_scroll +1") {
            ++cursor;
        } else if (c.rfind("browsed_song '" + field + "' ", 0) == 0) {
            const std::string value = Unquote(c.substr(("browsed_song '" + field + "' ").size()));
            written.push_back(value);
            if (cursor < selection.size()) selection[cursor] = value;
            if (cursor < sidelist.size()) sidelist[cursor] = value;
        } else if (c.rfind("set_var ", 0) == 0) {
            std::string rest = c.substr(8);
            std::string name;
            if (!rest.empty() && rest[0] == '\'') {
                const size_t end = rest.find('\'', 1);
                name = rest.substr(1, end - 1);
                rest = rest.substr(end + 1);
            } else {
                const size_t end = rest.find(' ');
                name = rest.substr(0, end);
                rest = end == std::string::npos ? "" : rest.substr(end);
            }
            while (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
            vars[name] = Unquote(rest);
        }
        return S_OK;
    }

    HRESULT GetInfo(const char* command, double* result) override {
        const std::string c = command;
        if (c == "file_count sideview" && sideviewShowsSidelist) {
            *result = static_cast<double>(sidelist.size());
            return S_OK;
        }
        if (c == std::string("effect_show_gui '") + kName + "'") {
            *result = windowOpen;
            return S_OK;
        }
        if (c == "get_var '@$colorscheme'") {
            *result = colorScheme;
            return S_OK;
        }
        return E_FAIL;
    }

    HRESULT GetStringInfo(const char* command, void* result, int size) override {
        const std::string c = command;
        std::string value;
        if (c == "get_browsed_song '" + field + "'") {
            if (cursor >= sidelist.size()) return E_FAIL;
            value = sidelist[cursor];
            ++fieldReads;
        } else if (c == "get_browsed_filepath") {
            value = browsedPath;
        } else if (c == "setting 'language'") {
            value = language;
        } else if (c.rfind("get_var ", 0) == 0) {
            value = vars[c.substr(8)];
        } else {
            return E_FAIL;
        }
        std::snprintf(static_cast<char*>(result), static_cast<size_t>(size), "%s", value.c_str());
        return value.empty() ? S_FALSE : S_OK;
    }

    HRESULT DeclareParameter(void* parameter, int type, int id, const char* name,
                             const char* /*shortName*/, float defaultValue) override {
        params.push_back({parameter, type, id, name, defaultValue});
        if (type == VDJPARAM_SWITCH) *static_cast<int*>(parameter) = savedDebugLog;
        if (type == VDJPARAM_STRING && !savedField.empty()) {
            std::snprintf(static_cast<char*>(parameter), static_cast<size_t>(defaultValue), "%s",
                          savedField.c_str());
        }
        return S_OK;
    }

    HRESULT GetSongBuffer(int, int, short**) override { return E_NOTIMPL; }
};

// --------------------------------------------------------------------------
// Helpers

static std::filesystem::path ListFile() {
    wchar_t buffer[MAX_PATH * 4];
    const DWORD length = GetModuleFileNameW(nullptr, buffer, MAX_PATH * 4);
    return std::filesystem::path(std::wstring(buffer, length)).parent_path() / kListFileName;
}

static void WriteList(const std::string& text) {
    std::FILE* f = nullptr;
    if (_wfopen_s(&f, ListFile().c_str(), L"wb") != 0 || !f) return;
    std::fwrite(text.data(), 1, text.size(), f);
    std::fclose(f);
}

static std::string ReadList() {
    std::FILE* f = nullptr;
    if (_wfopen_s(&f, ListFile().c_str(), L"rb") != 0 || !f) return {};
    std::string text;
    char buffer[1024];
    size_t read = 0;
    while ((read = std::fread(buffer, 1, sizeof(buffer), f)) > 0) text.append(buffer, read);
    std::fclose(f);
    return text;
}

// The plugin as VirtualDJ creates it: through DllGetClassObject, with the
// callbacks set before OnLoad. hInstance null = the test executable, so the
// list file is the one next to it.
struct Session {
    FakeVdj vdj;
    TagButtonsPlugin* plugin = nullptr;

    explicit Session(const std::string& list, int savedDebugLog = 0,
                     const std::string& savedField = "") {
        WriteList(list);
        vdj.savedDebugLog = savedDebugLog;
        vdj.savedField = savedField;
        void* object = nullptr;
#if TAGBUTTONS_DSP
        DllGetClassObject(CLSID_VdjPlugin8, IID_IVdjPluginDsp8, &object);
#else
        DllGetClassObject(CLSID_VdjPlugin8, IID_IVdjPluginBasic8, &object);
#endif
        plugin = static_cast<TagButtonsPlugin*>(static_cast<PluginBase*>(object));
        plugin->cb = &vdj;
        plugin->hInstance = nullptr;
        plugin->OnLoad();
    }
    ~Session() {
        plugin->Release();
        std::error_code ec;
        std::filesystem::remove(ListFile(), ec);
    }

    std::string Open() {
        TVdjPluginInterface8 ui{};
        plugin->OnGetUserInterface(&ui);
        return ui.Xml ? ui.Xml : "";
    }
    // A skin button press: VirtualDJ sets the parameter to 1, then back to 0.
    void Press(const std::string& name) {
        const FakeVdj::Param* p = vdj.Find(name);
        CHECK(p != nullptr && p->type == VDJPARAM_BUTTON);
        if (!p) return;
        *static_cast<int*>(p->ptr) = 1;
        plugin->OnParameter(p->id);
        *static_cast<int*>(p->ptr) = 0;
        plugin->OnParameter(p->id);
    }
    void Tick() { PluginTestAccess::Tick(*plugin); }
    std::string Field() const {
        return static_cast<const char*>(vdj.Find("Tag field")->ptr);
    }
};

// --------------------------------------------------------------------------
// Tests

static void TestDeclarations() {
    Session s("a\nb\n");
    const auto& params = s.vdj.params;
    // Settings first, so VirtualDJ saves them as "... 0=" and "... 1=".
    const FakeVdj::Param* log = s.vdj.Find("Debug log");
    const FakeVdj::Param* field = s.vdj.Find("Tag field");
    CHECK(log && log->type == VDJPARAM_SWITCH && log->id == 0 && log->defaultValue == 0);
    CHECK(field && field->type == VDJPARAM_STRING && field->id == 1 && field->defaultValue >= 8);
    // Buttons: ids follow without gaps, names are unique and meaningful.
    int buttons = 0;
    std::map<std::string, int> names;
    for (const auto& p : params) {
        ++names[p.name];
        if (p.type != VDJPARAM_BUTTON) continue;
        CHECK(p.id == 2 + buttons);
        CHECK(p.name.rfind("Button", 0) != 0);
        ++buttons;
    }
    CHECK(buttons == static_cast<int>(params.size()) - 2);
    for (const auto& n : names) CHECK(n.second == 1);
    for (const char* name : {"Settings", "Done", "Add tag", "Reload list", "Refresh", "Move left",
                             "Move right", "New group", "Delete", "Close", "Toggle log",
                             "Next field", "Tag 1", "Tag 64", "Select 1", "Select 64"}) {
        CHECK(s.vdj.Find(name) != nullptr);
    }
    // Defaults on a clean install: log off, Comment.
    CHECK(!DebugLogEnabled());
    CHECK(s.Field() == "comment");
}

static void TestSkinActionsMatchButtons() {
    Session s("a\nb\n\nc\n");
    TVdjPluginInterface8 ui{};
    CHECK(s.plugin->OnGetUserInterface(&ui) == S_OK);
    CHECK(ui.Type == VDJINTERFACE_SKIN);
    CHECK(ui.Xml != nullptr && ui.ImageBuffer != nullptr && ui.ImageSize > 8);
    CHECK(std::memcmp(ui.ImageBuffer, "\x89PNG", 4) == 0);
    const std::string xml = ui.Xml;
    // Every skin action is "effect_button N" with N the button's number
    // among the declared buttons.
    for (const char* name : {"Settings", "Done", "Add tag", "Reload list", "Refresh",
                             "Move left", "Move right", "New group", "Delete", "Close",
                             "Toggle log", "Next field", "Tag 1", "Tag 3", "Select 1"}) {
        const std::string action =
            "action=\"effect_button " + std::to_string(s.vdj.ButtonNumber(name)) + "\"";
        CHECK(xml.find(action) != std::string::npos);
        if (xml.find(action) == std::string::npos) std::printf("  missing %s\n", name);
    }
    // Only three tags: no button for a fourth.
    CHECK(xml.find("action=\"effect_button " + std::to_string(s.vdj.ButtonNumber("Tag 4")) +
                   "\"") == std::string::npos);
    CHECK(xml.find("action=\"effect_dock_gui\"") != std::string::npos);
    // The main view is shown first.
    CHECK(s.vdj.vars["tagbuttons_view"] == "0");
}

static void TestToggleTag() {
    Session s("Peak Time\nB\n");
    s.Open();
    s.vdj.selection = {"#rock", ""};
    s.Press("Tag 1");
    CHECK((s.vdj.written == std::vector<std::string>{"#rock #Peak_Time", "#Peak_Time"}));
    CHECK(s.vdj.vars["tagbuttons_state_0"] == "2");  // on for every track
    CHECK(s.vdj.vars["tagbuttons_state_1"] == "0");
    CHECK(s.vdj.vars["tagbuttons_status"].find("Peak Time") != std::string::npos);
    CHECK(s.vdj.sidelist.empty());
    CHECK(s.vdj.commands.back() == "browser_window 'songs'" ||
          s.vdj.IndexOf("browser_window 'songs'") != std::string::npos);
    // Second press: every track has it, so it is removed from all.
    s.vdj.written.clear();
    s.Press("Tag 1");
    CHECK((s.vdj.written == std::vector<std::string>{"#rock", ""}));
    CHECK(s.vdj.vars["tagbuttons_state_0"] == "0");
}

static void TestSidelistInUse() {
    Session s("a\n");
    s.Open();
    s.vdj.sidelist = {"user's own"};
    s.vdj.selection = {""};
    s.Press("Tag 1");
    CHECK(s.vdj.written.empty());
    CHECK(s.vdj.sidelist.size() == 1);
    CHECK(s.vdj.vars["tagbuttons_status"] == Tr(Language::English, Text::SidelistNotEmpty));
}

static void TestFieldSetting() {
    {
        // Restored by VirtualDJ: User 2.
        Session s("a\n", 0, "user2");
        s.vdj.field = "user 2";
        s.Open();
        s.vdj.selection = {""};
        s.Press("Tag 1");
        CHECK((s.vdj.written == std::vector<std::string>{"#a"}));
        // Next field: User 2 -> Comment, saved in the parameter VirtualDJ keeps.
        s.Press("Settings");
        CHECK(s.vdj.vars["tagbuttons_field"] == "2");
        s.Press("Next field");
        CHECK(s.Field() == "comment");
        CHECK(s.vdj.vars["tagbuttons_field"] == "0");
        s.Press("Next field");
        CHECK(s.Field() == "user1");
        // In the main view the field buttons are hidden.
        s.Press("Done");
        CHECK(s.vdj.vars["tagbuttons_field"] == "3");
    }
    {
        // Garbage in the INI: Comment.
        Session s("a\n", 0, "nonsense");
        s.Open();
        s.vdj.selection = {""};
        s.Press("Tag 1");
        CHECK((s.vdj.written == std::vector<std::string>{"#a"}));
        CHECK(s.vdj.Sent("browsed_song 'comment' \"#a\""));
    }
}

static void TestDebugLogSetting() {
    {
        Session s("a\n", 1);  // restored as on
        CHECK(DebugLogEnabled());
        s.Open();
        s.Press("Settings");
        CHECK(s.vdj.vars["tagbuttons_debug_log"] == "1");
        s.Press("Toggle log");
        CHECK(!DebugLogEnabled());
        CHECK(*static_cast<int*>(s.vdj.Find("Debug log")->ptr) == 0);
        CHECK(s.vdj.vars["tagbuttons_debug_log"] == "0");
        s.Press("Done");
        CHECK(s.vdj.vars["tagbuttons_debug_log"] == "2");  // hidden in the main view
    }
    std::error_code ec;
    std::filesystem::remove(ListFile().parent_path() / "tag-buttons-debug.log", ec);
    std::filesystem::remove(ListFile().parent_path() / "tag-buttons-debug-skin.xml", ec);
    std::filesystem::remove(ListFile().parent_path() / "tag-buttons-debug-skin.png", ec);
}

static void TestSettingsEditing() {
    Session s("a\nb\n\nc\n");
    s.vdj.selection = {"#a"};
    s.Open();
    s.Tick();  // the read on opening
    CHECK(s.vdj.fieldReads == 1);
    s.Press("Settings");
    CHECK(s.vdj.vars["tagbuttons_view"] == "1");
    CHECK(s.vdj.vars["tagbuttons_has_selection"] == "0");  // hint shown
    CHECK(s.vdj.vars["tagbuttons_slotlabel_0"] == "a");
    CHECK(s.vdj.vars["tagbuttons_slotlabel_4"] == "c");  // groups start a new row
    CHECK(s.vdj.vars["tagbuttons_sep_1"] == "1");
    // Select "b", move it left, then into a group of its own.
    s.Press("Select 2");
    CHECK(s.vdj.vars["tagbuttons_has_selection"] == "1");
    CHECK(s.vdj.vars["tagbuttons_slotlabel_1"] == "> b <");
    s.Press("Move left");
    CHECK(ReadList() == "b\na\n\nc\n");
    // "b" gets a group of its own, right after the group it was in.
    s.Press("New group");
    CHECK(ReadList() == "a\n\nb\n\nc\n");
    // Second click on the selected slot deselects it.
    s.Press("Select 1");
    s.Press("Select 1");
    CHECK(s.vdj.vars["tagbuttons_has_selection"] == "0");
    // Delete "c" (slot 9: rows a | b | c).
    s.Press("Select 9");
    s.Press("Delete");
    CHECK(ReadList() == "a\n\nb\n");
    // Back to the buttons: the list changed, so the window is rebuilt.
    s.vdj.commands.clear();
    s.Press("Done");
    const size_t off = s.vdj.IndexOf("effect_show_gui off");
    const size_t on = s.vdj.IndexOf("effect_show_gui on");
    CHECK(off != std::string::npos && on != std::string::npos && off < on);
    // VirtualDJ rebuilds the window, which shows the main view. The rebuild is
    // not the user opening the window: no new read of the selection.
    s.Open();
    CHECK(s.vdj.vars["tagbuttons_view"] == "0");
    s.Tick();
    CHECK(s.vdj.fieldReads == 1);
}

static void TestReloadList() {
    Session s("a\n");
    s.Open();
    s.Press("Settings");
    WriteList("x\ny\n\nz\n");
    s.Press("Reload list");
    CHECK(s.vdj.vars["tagbuttons_slotlabel_0"] == "x");
    CHECK(s.vdj.vars["tagbuttons_slotlabel_4"] == "z");
}

static void TestAddTag() {
    Session s("a\n");
    s.Open();
    s.Press("Settings");
    s.Press("Add tag");
    bool dialog = false;
    for (const auto& c : s.vdj.commands) {
        if (c.rfind("set_var_dialog $tagbuttons_new_word ", 0) == 0) dialog = true;
    }
    CHECK(dialog);
    // Dialog still open: nothing yet.
    CHECK(!PluginTestAccess::PollNewWord(*s.plugin));
    // The user enters a name.
    s.vdj.vars["$tagbuttons_new_word"] = "  Peak, Time | 2 ";
    CHECK(PluginTestAccess::PollNewWord(*s.plugin));
    CHECK(ReadList() == "a\nPeak, Time | 2\n");
    CHECK(s.vdj.vars["$tagbuttons_new_word"].empty());
    // A duplicate is refused.
    s.vdj.vars["$tagbuttons_new_word"] = "A";
    CHECK(PluginTestAccess::PollNewWord(*s.plugin));
    CHECK(ReadList() == "a\nPeak, Time | 2\n");
    CHECK(s.vdj.vars["tagbuttons_status"] ==
          Tr(Language::English, Text::CannotAddButton, {"A"}));
}

static void TestSelectionWatch() {
    Session s("a\n");
    s.vdj.selection = {"#a"};
    s.Open();
    // Opening the window reads the selection on the first tick.
    s.Tick();
    CHECK(s.vdj.fieldReads == 1);
    CHECK(s.vdj.vars["tagbuttons_state_0"] == "2");
    // Same browsed track: nothing.
    s.Tick();
    CHECK(s.vdj.fieldReads == 1);
    // Another track browsed: read again.
    s.vdj.browsedPath = "C:\\Music\\b.mp3";
    s.vdj.selection = {""};
    s.Tick();
    CHECK(s.vdj.fieldReads == 2);
    CHECK(s.vdj.vars["tagbuttons_state_0"] == "0");
    // Window closed: open until two closed readings in a row.
    CHECK(PluginTestAccess::WindowStillOpen(*s.plugin));
    s.vdj.windowOpen = 0;
    CHECK(PluginTestAccess::WindowStillOpen(*s.plugin));
    CHECK(!PluginTestAccess::WindowStillOpen(*s.plugin));
}

static void TestWindowNotSeenOpenYet() {
    Session s("a\n");
    s.vdj.windowOpen = 0;  // VirtualDJ has not shown it yet
    s.Open();
    CHECK(PluginTestAccess::WindowStillOpen(*s.plugin));
    CHECK(PluginTestAccess::WindowStillOpen(*s.plugin));
    CHECK(PluginTestAccess::WindowStillOpen(*s.plugin));
}

static void TestColourSchemeChange() {
    Session s("a\n");
    s.Open();
    s.vdj.colorScheme = 2;
    s.vdj.commands.clear();
    for (int i = 0; i < 7; ++i) s.Tick();
    CHECK(s.vdj.Sent("effect_show_gui off") && s.vdj.Sent("effect_show_gui on"));
    // The rebuilt window uses the Daylight colours.
    const std::string xml = s.Open();
    CHECK(xml.find("<off color=\"#EEEEEE\"") != std::string::npos);
}

static void TestLanguage() {
    Session s("a\n");
    s.vdj.language = "Ukrainian";
    const std::string xml = s.Open();
    CHECK(xml.find(EscapeXml(Tr(Language::Ukrainian, Text::DebugLog))) != std::string::npos);
    CHECK(xml.find("text=\"Debug log\"") == std::string::npos);
}

static void TestEmptyAndMissingList() {
    // No file at all: the plugin starts with no buttons and does not create it.
    std::error_code ec;
    std::filesystem::remove(ListFile(), ec);
    FakeVdj vdj;
    void* object = nullptr;
#if TAGBUTTONS_DSP
    DllGetClassObject(CLSID_VdjPlugin8, IID_IVdjPluginDsp8, &object);
#else
    DllGetClassObject(CLSID_VdjPlugin8, IID_IVdjPluginBasic8, &object);
#endif
    auto* plugin = static_cast<TagButtonsPlugin*>(static_cast<PluginBase*>(object));
    plugin->cb = &vdj;
    plugin->hInstance = nullptr;
    plugin->OnLoad();
    TVdjPluginInterface8 ui{};
    plugin->OnGetUserInterface(&ui);
    CHECK(std::string(ui.Xml).find(EscapeXml(Tr(Language::English, Text::NoButtons))) !=
          std::string::npos);
    CHECK(!std::filesystem::exists(ListFile()));
    plugin->Release();
}

static void TestCloseButton() {
    Session s("a\n");
    s.Open();
    s.vdj.commands.clear();
    s.Press("Close");
    const size_t active = s.vdj.IndexOf(std::string("effect_active '") + kName + "' off");
    const size_t gui = s.vdj.IndexOf("effect_show_gui off");
    CHECK(active != std::string::npos && gui != std::string::npos && active < gui);
}

static void TestVariant() {
    Session s("a\n");
    TVdjPluginInfo8 info{};
    CHECK(s.plugin->OnGetPluginInfo(&info) == S_OK);
    CHECK(info.PluginName != nullptr && info.Author != nullptr && info.Version != nullptr);
#if TAGBUTTONS_DSP
    CHECK(std::string(info.PluginName) == "Tag Buttons FX");
    // Switching the effect on and off opens and closes the window.
    s.vdj.commands.clear();
    s.plugin->OnStart();
    CHECK(s.vdj.Sent("effect_show_gui on"));
    s.plugin->OnStop();
    CHECK(s.vdj.Sent("effect_show_gui off"));
    float samples[4] = {0.25f, -0.5f, 1.0f, 0.0f};
    CHECK(s.plugin->OnProcessSamples(samples, 2) == S_OK);
    CHECK(samples[0] == 0.25f && samples[1] == -0.5f && samples[2] == 1.0f);
#else
    CHECK(std::string(info.PluginName) == "Tag Buttons");
#endif
}

static void TestClassFactory() {
    void* object = nullptr;
    CHECK(DllGetClassObject(IID_IVdjPluginBasic8, IID_IVdjPluginBasic8, &object) ==
          CLASS_E_CLASSNOTAVAILABLE);
#if TAGBUTTONS_DSP
    CHECK(DllGetClassObject(CLSID_VdjPlugin8, IID_IVdjPluginBasic8, &object) ==
          CLASS_E_CLASSNOTAVAILABLE);
    CHECK(DllGetClassObject(CLSID_VdjPlugin8, IID_IVdjPluginDsp8, &object) == S_OK);
#else
    CHECK(DllGetClassObject(CLSID_VdjPlugin8, IID_IVdjPluginStartStop8, &object) == S_OK);
#endif
    if (object) static_cast<IVdjPlugin8*>(static_cast<PluginBase*>(object))->Release();
}

int main() {
    TestDeclarations();
    TestSkinActionsMatchButtons();
    TestToggleTag();
    TestSidelistInUse();
    TestFieldSetting();
    TestDebugLogSetting();
    TestSettingsEditing();
    TestReloadList();
    TestAddTag();
    TestSelectionWatch();
    TestWindowNotSeenOpenYet();
    TestColourSchemeChange();
    TestLanguage();
    TestEmptyAndMissingList();
    TestCloseButton();
    TestVariant();
    TestClassFactory();
    if (g_failures == 0) std::printf("All plugin tests passed (%s)\n", kName);
    return g_failures == 0 ? 0 : 1;
}
