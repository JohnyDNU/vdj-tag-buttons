#include "storage.h"

#include <cstdio>

namespace tagbuttons {

namespace {

// C stdio, not <fstream>: iostreams add locale code to the static runtime
// and make the binary noticeably larger.
std::FILE* OpenFile(const std::filesystem::path& file, bool write) {
#if defined(_WIN32)
    std::FILE* stream = nullptr;
    return _wfopen_s(&stream, file.c_str(), write ? L"wb" : L"rb") == 0 ? stream : nullptr;
#else
    return std::fopen(file.c_str(), write ? "wb" : "rb");
#endif
}

bool ReadAll(const std::filesystem::path& file, std::string& content) {
    std::FILE* in = OpenFile(file, false);
    if (!in) return false;
    content.clear();
    char buffer[4096];
    size_t read = 0;
    while ((read = std::fread(buffer, 1, sizeof(buffer), in)) > 0) content.append(buffer, read);
    const bool ok = !std::ferror(in);
    std::fclose(in);
    if (!ok) return false;
    // Strip a UTF-8 BOM written by some Windows editors.
    if (content.compare(0, 3, "\xEF\xBB\xBF") == 0) content.erase(0, 3);
    return true;
}

// Writes to a temporary file first so a crash cannot leave a half-written list.
bool WriteAll(const std::filesystem::path& file, const std::string& content) {
    std::filesystem::path temp = file;
    temp += ".tmp";
    std::FILE* out = OpenFile(temp, true);
    if (!out) return false;
    const bool written = std::fwrite(content.data(), 1, content.size(), out) == content.size();
    const bool closed = std::fclose(out) == 0;
    std::error_code ec;
    if (!written || !closed) {
        std::filesystem::remove(temp, ec);
        return false;
    }
    std::filesystem::rename(temp, file, ec);
    return !ec;
}

}  // namespace

bool LoadWordList(const std::filesystem::path& file, WordList& list) {
    std::string content;
    if (!ReadAll(file, content)) {
        list.clear();
        return false;
    }
    list = ParseWordList(content);
    return true;
}

bool SaveWordList(const std::filesystem::path& file, const WordList& list) {
    return WriteAll(file, SerializeWordList(list) + "\n");
}

}  // namespace tagbuttons
