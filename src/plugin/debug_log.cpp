#include "plugin/debug_log.h"

#include <cstdarg>
#include <cstdio>

#if defined(_WIN32)
#include <windows.h>

#include <string>
#endif

namespace tagbuttons {

namespace {
bool g_debugLogEnabled = false;
}  // namespace

void SetDebugLogEnabled(bool enabled) { g_debugLogEnabled = enabled; }
bool DebugLogEnabled() { return g_debugLogEnabled; }

#if defined(_WIN32)

namespace {

// Directory (with trailing slash) of the module that contains this code.
std::wstring ModuleDirectory() {
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&ModuleDirectory), &module)) {
        return {};
    }
    wchar_t buffer[MAX_PATH * 4];
    const DWORD length = GetModuleFileNameW(module, buffer, static_cast<DWORD>(std::size(buffer)));
    if (length == 0 || length >= std::size(buffer)) return {};
    std::wstring path(buffer, length);
    const size_t slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return {};
    return path.substr(0, slash + 1);
}

std::wstring LogPath() {
    const std::wstring dir = ModuleDirectory();
    return dir.empty() ? dir : dir + L"tag-buttons-debug.log";
}

}  // namespace

void DebugDump(const char* fileName, const std::string& data) {
    if (!g_debugLogEnabled) return;
    const std::wstring dir = ModuleDirectory();
    if (dir.empty()) return;
    std::wstring path = dir;
    for (const char* p = fileName; *p; ++p) path += static_cast<wchar_t>(*p);
    FILE* file = nullptr;
    if (_wfopen_s(&file, path.c_str(), L"wb") != 0 || !file) return;
    std::fwrite(data.data(), 1, data.size(), file);
    std::fclose(file);
}

namespace {
void WriteLine(const char* format, va_list args) {
    static const std::wstring path = LogPath();
    if (path.empty()) return;
    char message[1024];
    std::vsnprintf(message, sizeof(message), format, args);
    SYSTEMTIME now;
    GetLocalTime(&now);
    FILE* file = nullptr;
    if (_wfopen_s(&file, path.c_str(), L"a") != 0 || !file) return;
    std::fprintf(file, "%02d:%02d:%02d.%03d %s\n", now.wHour, now.wMinute, now.wSecond,
                 now.wMilliseconds, message);
    std::fclose(file);
}
}  // namespace

void DebugLog(const char* format, ...) {
    if (!g_debugLogEnabled) return;
    va_list args;
    va_start(args, format);
    WriteLine(format, args);
    va_end(args);
}

#else

void DebugLog(const char* /*format*/, ...) {}
void DebugDump(const char* /*fileName*/, const std::string& /*data*/) {}

#endif

}  // namespace tagbuttons
