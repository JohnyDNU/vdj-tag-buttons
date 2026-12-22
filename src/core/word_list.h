// Parsing and serialization of the button list file.
//
// File format: one tag per line; an empty line separates groups.
//   hip-hop
//   R&B
//   pop
//
//   lyrics
//   instrumental
// Whitespace around a line is ignored. Several empty lines count as one, and
// empty lines at the start and the end are dropped. Any other character,
// ',' and '|' included, is part of the tag.
#pragma once

#include <string>
#include <vector>

namespace tagbuttons {

using WordGroup = std::vector<std::string>;
using WordList = std::vector<WordGroup>;

// Removes leading and trailing ASCII whitespace (including CR/LF).
std::string Trim(const std::string& text);

WordList ParseWordList(const std::string& text);
// Always the current (one tag per line) format, without a final line end.
std::string SerializeWordList(const WordList& list);

// Total number of words across all groups.
size_t CountWords(const WordList& list);

// Returns the word at a flat index (groups concatenated in order), or nullptr.
const std::string* WordAt(const WordList& list, size_t flatIndex);

// Appends a word to the last group (creates a group if the list is empty).
// Returns false if the word is empty or already exists.
bool AddWord(WordList& list, const std::string& word);

// Inserts a word right after the word at `flatIndex`, in the same group.
// Same checks as AddWord.
bool AddWordAfter(WordList& list, size_t flatIndex, const std::string& word);

// Removes the word at a flat index; drops the group if it becomes empty.
bool RemoveWordAt(WordList& list, size_t flatIndex);

// Moves the word one place left (delta -1) or right (+1) in the flat order.
// At the edge of a group the word crosses into the neighbouring group (its
// flat index stays the same then). Empty groups are dropped. `flatIndex` is
// updated to the word's new position. Returns false if nothing moved.
bool MoveWord(WordList& list, size_t& flatIndex, int delta);

// Moves the word into a new group of its own, placed right after its current
// group. Returns false if it is already alone in its group.
bool MoveWordToNewGroup(WordList& list, size_t& flatIndex);

}  // namespace tagbuttons
