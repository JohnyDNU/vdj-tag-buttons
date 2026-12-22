#include "word_list.h"

#include "field_value.h"

namespace tagbuttons {

namespace {

bool IsSpace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

std::vector<std::string> Split(const std::string& text, char separator) {
    std::vector<std::string> parts;
    std::string current;
    for (char c : text) {
        if (c == separator) {
            parts.push_back(current);
            current.clear();
        } else {
            current += c;
        }
    }
    parts.push_back(current);
    return parts;
}

}  // namespace

std::string Trim(const std::string& text) {
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && IsSpace(text[begin])) ++begin;
    while (end > begin && IsSpace(text[end - 1])) --end;
    return text.substr(begin, end - begin);
}

WordList ParseWordList(const std::string& text) {
    WordList list;
    WordGroup group;
    for (const std::string& rawLine : Split(text, '\n')) {
        const std::string word = Trim(rawLine);
        if (!word.empty()) {
            group.push_back(word);
        } else if (!group.empty()) {
            list.push_back(group);
            group.clear();
        }
    }
    if (!group.empty()) list.push_back(group);
    return list;
}

std::string SerializeWordList(const WordList& list) {
    std::string out;
    for (size_t g = 0; g < list.size(); ++g) {
        if (g > 0) out += "\n\n";
        for (size_t w = 0; w < list[g].size(); ++w) {
            if (w > 0) out += "\n";
            out += list[g][w];
        }
    }
    return out;
}

size_t CountWords(const WordList& list) {
    size_t count = 0;
    for (const WordGroup& group : list) count += group.size();
    return count;
}

const std::string* WordAt(const WordList& list, size_t flatIndex) {
    for (const WordGroup& group : list) {
        if (flatIndex < group.size()) return &group[flatIndex];
        flatIndex -= group.size();
    }
    return nullptr;
}

namespace {

// Returns the cleaned word, or an empty string if it cannot be added.
std::string CheckNewWord(const WordList& list, const std::string& word) {
    const std::string clean = Trim(word);
    if (clean.empty()) return {};
    for (const WordGroup& group : list) {
        for (const std::string& existing : group) {
            if (WordsEqual(existing, clean)) return {};
        }
    }
    return clean;
}

bool Locate(const WordList& list, size_t flatIndex, size_t& g, size_t& w) {
    for (g = 0; g < list.size(); ++g) {
        if (flatIndex < list[g].size()) {
            w = flatIndex;
            return true;
        }
        flatIndex -= list[g].size();
    }
    return false;
}

size_t FlatIndexOf(const WordList& list, size_t g, size_t w) {
    size_t flat = 0;
    for (size_t i = 0; i < g; ++i) flat += list[i].size();
    return flat + w;
}

}  // namespace

bool AddWord(WordList& list, const std::string& word) {
    const std::string clean = CheckNewWord(list, word);
    if (clean.empty()) return false;
    if (list.empty()) list.emplace_back();
    list.back().push_back(clean);
    return true;
}

bool AddWordAfter(WordList& list, size_t flatIndex, const std::string& word) {
    size_t g = 0, w = 0;
    if (!Locate(list, flatIndex, g, w)) return AddWord(list, word);
    const std::string clean = CheckNewWord(list, word);
    if (clean.empty()) return false;
    list[g].insert(list[g].begin() + static_cast<std::ptrdiff_t>(w + 1), clean);
    return true;
}

bool MoveWord(WordList& list, size_t& flatIndex, int delta) {
    size_t g = 0, w = 0;
    if (!Locate(list, flatIndex, g, w) || (delta != -1 && delta != 1)) return false;
    WordGroup& group = list[g];
    if (delta < 0 && w > 0) {
        std::swap(group[w], group[w - 1]);
        --flatIndex;
        return true;
    }
    if (delta > 0 && w + 1 < group.size()) {
        std::swap(group[w], group[w + 1]);
        ++flatIndex;
        return true;
    }
    // Cross into the neighbouring group; the flat position does not change.
    if (delta < 0 && g == 0) return false;
    if (delta > 0 && g + 1 == list.size()) return false;
    const std::string word = group[w];
    group.erase(group.begin() + static_cast<std::ptrdiff_t>(w));
    if (delta < 0) {
        list[g - 1].push_back(word);
    } else {
        list[g + 1].insert(list[g + 1].begin(), word);
    }
    if (group.empty()) list.erase(list.begin() + static_cast<std::ptrdiff_t>(g));
    return true;
}

bool MoveWordToNewGroup(WordList& list, size_t& flatIndex) {
    size_t g = 0, w = 0;
    if (!Locate(list, flatIndex, g, w) || list[g].size() < 2) return false;
    const std::string word = list[g][w];
    list[g].erase(list[g].begin() + static_cast<std::ptrdiff_t>(w));
    list.insert(list.begin() + static_cast<std::ptrdiff_t>(g + 1), WordGroup{word});
    flatIndex = FlatIndexOf(list, g + 1, 0);
    return true;
}

bool RemoveWordAt(WordList& list, size_t flatIndex) {
    for (size_t g = 0; g < list.size(); ++g) {
        WordGroup& group = list[g];
        if (flatIndex < group.size()) {
            group.erase(group.begin() + static_cast<std::ptrdiff_t>(flatIndex));
            if (group.empty()) list.erase(list.begin() + static_cast<std::ptrdiff_t>(g));
            return true;
        }
        flatIndex -= group.size();
    }
    return false;
}

}  // namespace tagbuttons
