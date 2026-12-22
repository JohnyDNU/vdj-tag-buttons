// A track field as a list of values separated by `separator` (whitespace
// around values is ignored); the plugin uses a space ("#rock #pop").
#pragma once

#include <string>
#include <vector>

namespace tagbuttons {

// Case-insensitive for ASCII letters only; other bytes must match exactly.
bool WordsEqual(const std::string& a, const std::string& b);

std::vector<std::string> SplitFieldValue(const std::string& value, char separator);
std::string JoinFieldValue(const std::vector<std::string>& values, char separator);

bool FieldContainsWord(const std::string& value, const std::string& word, char separator);

// Removes `word` if present, otherwise appends it. Other values keep their order.
// If `added` is not null, it receives true when the word was added.
std::string ToggleWord(const std::string& value, const std::string& word, char separator,
                       bool* added = nullptr);

}  // namespace tagbuttons
