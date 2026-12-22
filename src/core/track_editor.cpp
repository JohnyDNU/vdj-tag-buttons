#include "track_editor.h"

#include "field_value.h"

#include <functional>

namespace tagbuttons {

namespace {

// "file_count sidelist" returns the main browser count, so the sidelist is
// shown in the sideview and the sideview is counted.
constexpr const char* kShowSidelist = "sideview sidelist";
constexpr const char* kSidelistCount = "file_count sideview";

int QueryCount(IHost& host, const char* script, bool& ok) {
    double value = 0;
    ok = host.QueryNumber(script, value);
    return ok ? static_cast<int>(value) : 0;
}

}  // namespace

WordState StateOf(const std::vector<std::string>& values, const std::string& word,
                  char separator) {
    size_t with = 0;
    for (const std::string& value : values) {
        if (FieldContainsWord(value, word, separator)) ++with;
    }
    if (values.empty() || with == 0) return WordState::Off;
    return with == values.size() ? WordState::On : WordState::Mixed;
}

namespace {

// Puts the selection into the sidelist and walks it one row at a time.
// Pass 1 reads every value. If `plan` is set, it sees all of them and returns
// the function that maps a value to its new value; pass 2 then writes only
// the tracks whose value changes.
using ValueMap = std::function<std::string(const std::string&)>;
using Planner = std::function<ValueMap(const std::vector<std::string>&)>;

ApplyResult WalkSelection(IHost& host, TagField field, std::vector<std::string>* values,
                          const Planner& plan) {
    ApplyResult result;
    bool ok = false;

    // The sidelist is scratch space: refuse if the user keeps tracks there.
    host.Send(kShowSidelist);
    if (QueryCount(host, kSidelistCount, ok) != 0 || !ok) {
        result.status = ok ? ApplyStatus::SidelistNotEmpty : ApplyStatus::HostError;
        return result;
    }
    if (!host.Send("sidelist_add")) {
        result.status = ApplyStatus::HostError;
        return result;
    }
    const int count = QueryCount(host, kSidelistCount, ok);
    if (!ok || count == 0) {
        result.status = ok ? ApplyStatus::NothingSelected : ApplyStatus::HostError;
        host.Send("sidelist_clear");
        return result;
    }

    const std::string property = FieldScriptName(field);
    const std::string getScript = "get_browsed_song '" + property + "'";
    host.Send("browser_window 'sidelist'");

    std::vector<std::string> current;
    host.Send("browser_scroll 'top'");
    for (int i = 0; i < count && result.status == ApplyStatus::Ok; ++i) {
        if (i > 0) host.Send("browser_scroll +1");
        std::string value;
        if (!host.QueryString(getScript, value)) {
            result.status = ApplyStatus::HostError;
            break;
        }
        current.push_back(value);
    }

    if (result.status == ApplyStatus::Ok && plan) {
        const ValueMap map = plan(current);
        host.Send("browser_scroll 'top'");
        for (int i = 0; i < count; ++i) {
            if (i > 0) host.Send("browser_scroll +1");
            const std::string replacement = map(current[i]);
            if (replacement == current[i]) continue;
            std::string quoted;
            if (!QuoteScriptString(replacement, quoted)) {
                ++result.tracksSkipped;
                continue;
            }
            if (!host.Send("browsed_song '" + property + "' " + quoted)) {
                result.status = ApplyStatus::HostError;
                break;
            }
            current[i] = replacement;
            ++result.tracksChanged;
        }
    }

    host.Send("sidelist_clear");
    host.Send("browser_window 'songs'");
    if (values) *values = current;
    return result;
}

}  // namespace

ApplyResult ScanSelection(IHost& host, TagField field, std::vector<std::string>& values) {
    return WalkSelection(host, field, &values, nullptr);
}

ApplyResult ToggleWordOnSelection(IHost& host, TagField field, const std::string& word,
                                  char separator, std::vector<std::string>* valuesAfter) {
    std::vector<std::string> all;
    ApplyResult result = WalkSelection(
        host, field, &all, [&](const std::vector<std::string>& values) -> ValueMap {
            const bool remove = StateOf(values, word, separator) == WordState::On;
            return [&word, separator, remove](const std::string& value) {
                const bool has = FieldContainsWord(value, word, separator);
                return has == remove ? ToggleWord(value, word, separator) : value;
            };
        });
    if (valuesAfter) *valuesAfter = all;
    return result;
}

std::string MakeHashtag(const std::string& word) {
    // A space inside a tag would split it when the field is read back.
    std::string tag = word;
    for (char& c : tag) {
        if (c == ' ' || c == '\t') c = '_';
    }
    if (!tag.empty() && tag[0] == '#') return tag;
    return "#" + tag;
}

}  // namespace tagbuttons
