// The button list file next to the plugin (format: see word_list.h).
// VirtualDJ does not keep button parameters between sessions, hence the
// file; the settings are parameters VirtualDJ keeps itself.
#pragma once

#include <filesystem>

#include "word_list.h"

namespace tagbuttons {

constexpr const char* kListFileName = "tag-buttons.txt";

// Missing file -> empty list (returns false, nothing is written).
bool LoadWordList(const std::filesystem::path& file, WordList& list);
bool SaveWordList(const std::filesystem::path& file, const WordList& list);

}  // namespace tagbuttons
