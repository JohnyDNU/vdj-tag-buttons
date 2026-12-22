// The VirtualDJ callbacks the core logic needs, so it can be tested without
// VirtualDJ.
#pragma once

#include <string>

namespace tagbuttons {

class IHost {
public:
    virtual ~IHost() = default;
    // Runs a VDJScript command. Returns false on failure.
    virtual bool Send(const std::string& script) = 0;
    // Evaluates a VDJScript query returning a number.
    virtual bool QueryNumber(const std::string& script, double& result) = 0;
    // Evaluates a VDJScript query returning a UTF-8 string.
    virtual bool QueryString(const std::string& script, std::string& result) = 0;
};

enum class TagField { Comment, User1, User2 };

// Value of the "Tag field" setting: "comment", "user1", "user2".
const char* FieldPropertyName(TagField field);

// Field name in VDJScript: 'comment', 'user 1', 'user 2' (with the space).
const char* FieldScriptName(TagField field);
// Name shown in the settings ("User 1"; Comment is translated).
const char* FieldDisplayName(TagField field);
// Comment -> User 1 -> User 2 -> Comment.
TagField NextField(TagField field);
// Reads a setting value (see FieldPropertyName); false if unknown.
bool ParseField(const std::string& text, TagField& field);

// Wraps a value in a VDJScript string literal. VDJScript has no documented
// escape, so a value with both quote kinds, a backtick or a control
// character is refused (returns false).
bool QuoteScriptString(const std::string& value, std::string& quoted);

}  // namespace tagbuttons
