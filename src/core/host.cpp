#include "host.h"

namespace tagbuttons {

const char* FieldPropertyName(TagField field) {
    switch (field) {
        case TagField::User1: return "user1";
        case TagField::User2: return "user2";
        case TagField::Comment: return "comment";
    }
    return "user1";
}

const char* FieldScriptName(TagField field) {
    switch (field) {
        case TagField::User1: return "user 1";
        case TagField::User2: return "user 2";
        case TagField::Comment: return "comment";
    }
    return "user 1";
}

const char* FieldDisplayName(TagField field) {
    switch (field) {
        case TagField::User1: return "User 1";
        case TagField::User2: return "User 2";
        case TagField::Comment: return "Comment";
    }
    return "User 1";
}

TagField NextField(TagField field) {
    switch (field) {
        case TagField::User1: return TagField::User2;
        case TagField::User2: return TagField::Comment;
        case TagField::Comment: return TagField::User1;
    }
    return TagField::User1;
}

bool ParseField(const std::string& text, TagField& field) {
    if (text == "user1") { field = TagField::User1; return true; }
    if (text == "user2") { field = TagField::User2; return true; }
    if (text == "comment") { field = TagField::Comment; return true; }
    return false;
}

bool QuoteScriptString(const std::string& value, std::string& quoted) {
    // Field values come from file tags: untrusted. Backticks start nested
    // script evaluation; control characters break the command line.
    for (const unsigned char c : value) {
        if (c == '`' || c < 0x20 || c == 0x7F) return false;
    }
    const bool hasSingle = value.find('\'') != std::string::npos;
    const bool hasDouble = value.find('"') != std::string::npos;
    if (hasSingle && hasDouble) return false;
    const char quote = hasDouble ? '\'' : '"';
    quoted.clear();
    quoted += quote;
    quoted += value;
    quoted += quote;
    return true;
}

}  // namespace tagbuttons
