// Diagnostic log: appends lines to tag-buttons-debug.log next to the plugin
// binary while the "Debug log" setting is on. Windows only; a no-op elsewhere.
#pragma once

#include <string>

namespace tagbuttons {

void SetDebugLogEnabled(bool enabled);
bool DebugLogEnabled();

void DebugLog(const char* format, ...);

// Writes `data` to a file with the given name next to the plugin binary
// (overwrites), while the log is on.
void DebugDump(const char* fileName, const std::string& data);

}  // namespace tagbuttons
