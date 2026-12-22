#include "field_value.h"

#include "word_list.h"

namespace tagbuttons {

namespace {

char AsciiLower(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

}  // namespace

bool WordsEqual(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (AsciiLower(a[i]) != AsciiLower(b[i])) return false;
    }
    return true;
}

std::vector<std::string> SplitFieldValue(const std::string& value, char separator) {
    std::vector<std::string> values;
    std::string current;
    auto flush = [&]() {
        std::string trimmed = Trim(current);
        if (!trimmed.empty()) values.push_back(trimmed);
        current.clear();
    };
    for (char c : value) {
        if (c == separator) {
            flush();
        } else {
            current += c;
        }
    }
    flush();
    return values;
}

std::string JoinFieldValue(const std::vector<std::string>& values, char separator) {
    std::string out;
    for (size_t i = 0; i < values.size(); ++i) {
        if (i > 0) {
            out += separator;
            if (separator != ' ') out += ' ';
        }
        out += values[i];
    }
    return out;
}

bool FieldContainsWord(const std::string& value, const std::string& word, char separator) {
    for (const std::string& existing : SplitFieldValue(value, separator)) {
        if (WordsEqual(existing, word)) return true;
    }
    return false;
}

std::string ToggleWord(const std::string& value, const std::string& word, char separator,
                       bool* added) {
    std::vector<std::string> values = SplitFieldValue(value, separator);
    bool removed = false;
    for (auto it = values.begin(); it != values.end();) {
        if (WordsEqual(*it, word)) {
            it = values.erase(it);
            removed = true;
        } else {
            ++it;
        }
    }
    if (!removed) values.push_back(Trim(word));
    if (added) *added = !removed;
    return JoinFieldValue(values, separator);
}

}  // namespace tagbuttons
