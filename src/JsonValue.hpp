#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace haylen::shaderc {

// A value of a JSON document with the line and the column where it starts, so a reader names the place of a mistake. The members of an object keep the order of the document.
struct JsonValue {
    enum class Kind { Null, Boolean, Number, String, Array, Object };

    // A member of an object, which holds a value, so its definition follows the one of the value.
    struct Member;

    Kind kind = Kind::Null;
    bool boolean = false;
    double number = 0.0;
    std::string text;
    std::vector<JsonValue> items;
    std::vector<Member> members;
    int line = 0;
    int column = 0;

    [[nodiscard]] const JsonValue* find(std::string_view key) const noexcept;
};

struct JsonValue::Member {
    std::string name;
    JsonValue value;
};

inline const JsonValue* JsonValue::find(std::string_view key) const noexcept {
    for (const Member& member : members) {
        if (member.name == key) {
            return &member.value;
        }
    }
    return nullptr;
}

} // namespace haylen::shaderc
