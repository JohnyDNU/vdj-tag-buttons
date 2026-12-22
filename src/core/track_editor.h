// Edits a word in a field of every track selected in the browser.
//
// VirtualDJ edits only the "browsed" track, so the selection is copied to
// the sidelist and walked one row at a time:
//   sideview sidelist -> file_count sideview (must be 0)
//   -> sidelist_add -> file_count sideview -> browser_window 'sidelist'
//   -> pass 1: get_browsed_song per row (browser_scroll 'top', +1, ...)
//   -> pass 2: browsed_song for rows that change
//   -> sidelist_clear -> browser_window 'songs'
#pragma once

#include <string>
#include <vector>

#include "host.h"

namespace tagbuttons {

enum class ApplyStatus {
    Ok,
    SidelistNotEmpty,  // the user's own tracks are in the sidelist
    NothingSelected,
    HostError,
};

struct ApplyResult {
    ApplyStatus status = ApplyStatus::Ok;
    int tracksChanged = 0;
    int tracksSkipped = 0;  // value could not be quoted for VDJScript
};

// State of a word over the selected tracks.
enum class WordState { Off, Mixed, On };

WordState StateOf(const std::vector<std::string>& values, const std::string& word, char separator);

// Reads the field of every selected track (no writes).
ApplyResult ScanSelection(IHost& host, TagField field, std::vector<std::string>& values);

// Button press: if every selected track has the word, remove it from all;
// otherwise add it to the tracks that lack it. `valuesAfter` receives the
// field values after the edit.
ApplyResult ToggleWordOnSelection(IHost& host, TagField field, const std::string& word,
                                  char separator,
                                  std::vector<std::string>* valuesAfter = nullptr);

// "#word" unless the word already starts with '#'.
std::string MakeHashtag(const std::string& word);

}  // namespace tagbuttons
