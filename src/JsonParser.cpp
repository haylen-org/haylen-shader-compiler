#include "JsonParser.hpp"

#include <charconv>
#include <cmath>
#include <format>
#include <locale>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>

#include "haylen/shaderc/CompileError.hpp"

namespace haylen::shaderc {

JsonParser::JsonParser(std::string_view value, const std::string& name) : text(value), file(name) {}

JsonValue JsonParser::parse(std::string_view text, const std::string& file) {
    JsonParser parser(text, file);
    parser.skipSpace();
    JsonValue value = parser.readValue(0);
    parser.skipSpace();
    if (!parser.atEnd()) {
        parser.fail("The document goes on after its value. A JSON document holds one value.");
    }
    return value;
}

JsonValue JsonParser::readValue(int depth) {
    if (atEnd()) {
        fail("The document ends where a value is expected.");
    }
    JsonValue value{.line = line, .column = getColumn()};
    const char character = peek();
    if (character == '{' || character == '[') {
        if (depth == kMaxDepth) {
            fail(std::format("The document nests more than {} arrays and objects.", kMaxDepth));
        }
        return character == '{' ? readObject(std::move(value), depth + 1) : readArray(std::move(value), depth + 1);
    }
    if (character == '"') {
        value.kind = JsonValue::Kind::String;
        value.text = readString();
    } else if (character == 't' || character == 'f') {
        value.kind = JsonValue::Kind::Boolean;
        value.boolean = character == 't';
        readWord(value.boolean ? "true" : "false");
    } else if (character == 'n') {
        readWord("null");
    } else {
        value.kind = JsonValue::Kind::Number;
        value.number = readNumber();
    }
    return value;
}

JsonValue JsonParser::readObject(JsonValue value, int depth) {
    value.kind = JsonValue::Kind::Object;
    ++position;
    skipSpace();
    if (!atEnd() && peek() == '}') {
        ++position;
        return value;
    }
    while (true) {
        skipSpace();
        if (atEnd() || peek() != '"') {
            fail("A key in double quotes is expected.");
        }
        std::string key = readString();
        if (value.find(key) != nullptr) {
            fail(std::format("The key \"{}\" is given twice in one object.", key));
        }
        skipSpace();
        if (atEnd() || peek() != ':') {
            fail("A colon is expected after the key.");
        }
        ++position;
        skipSpace();
        JsonValue member = readValue(depth);
        value.members.push_back({.name = std::move(key), .value = std::move(member)});
        skipSpace();
        if (!atEnd() && peek() == ',') {
            ++position;
            continue;
        }
        if (!atEnd() && peek() == '}') {
            ++position;
            return value;
        }
        fail("A comma or the end of the object is expected.");
    }
}

JsonValue JsonParser::readArray(JsonValue value, int depth) {
    value.kind = JsonValue::Kind::Array;
    ++position;
    skipSpace();
    if (!atEnd() && peek() == ']') {
        ++position;
        return value;
    }
    while (true) {
        skipSpace();
        value.items.push_back(readValue(depth));
        skipSpace();
        if (!atEnd() && peek() == ',') {
            ++position;
            continue;
        }
        if (!atEnd() && peek() == ']') {
            ++position;
            return value;
        }
        fail("A comma or the end of the array is expected.");
    }
}

std::string JsonParser::readString() {
    ++position;
    std::string out;
    while (true) {
        if (atEnd()) {
            fail("The string has no closing double quote.");
        }
        const char character = text[position];
        if (character == '"') {
            ++position;
            return out;
        }
        if (static_cast<unsigned char>(character) < 0x20) {
            fail("A string holds a control character, which JSON writes as an escape such as \"\\n\".");
        }
        if (character != '\\') {
            out += character;
            ++position;
            continue;
        }
        ++position;
        if (atEnd()) {
            fail("The string ends inside an escape.");
        }
        const char escape = text[position++];
        switch (escape) {
        case '"':
        case '\\':
        case '/':
            out += escape;
            break;
        case 'b':
            out += '\b';
            break;
        case 'f':
            out += '\f';
            break;
        case 'n':
            out += '\n';
            break;
        case 'r':
            out += '\r';
            break;
        case 't':
            out += '\t';
            break;
        case 'u':
            readCodePoint(out);
            break;
        default:
            fail(std::format("The escape \"\\{}\" does not exist in JSON.", escape));
        }
    }
}

// Writes the code point of a "\u" escape in UTF-8, joining the two halves of a surrogate pair.
void JsonParser::readCodePoint(std::string& out) {
    unsigned point = readHex();
    if (point >= 0xD800 && point <= 0xDBFF) {
        if (text.substr(position, 2) != "\\u") {
            fail("A high surrogate is not followed by its low surrogate.");
        }
        position += 2;
        const unsigned low = readHex();
        if (low < 0xDC00 || low > 0xDFFF) {
            fail("A high surrogate is not followed by its low surrogate.");
        }
        point = 0x10000 + ((point - 0xD800) << 10) + (low - 0xDC00);
    } else if (point >= 0xDC00 && point <= 0xDFFF) {
        fail("A low surrogate stands without its high surrogate.");
    }

    if (point < 0x80) {
        out += static_cast<char>(point);
    } else if (point < 0x800) {
        out += static_cast<char>(0xC0 | (point >> 6));
        out += static_cast<char>(0x80 | (point & 0x3F));
    } else if (point < 0x10000) {
        out += static_cast<char>(0xE0 | (point >> 12));
        out += static_cast<char>(0x80 | ((point >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (point & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (point >> 18));
        out += static_cast<char>(0x80 | ((point >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((point >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (point & 0x3F));
    }
}

unsigned JsonParser::readHex() {
    if (position + 4 > text.size()) {
        fail("An escape \"\\u\" needs four hexadecimal digits.");
    }
    unsigned value = 0;
    const auto [end, error] = std::from_chars(text.data() + position, text.data() + position + 4, value, 16);
    if (error != std::errc() || end != text.data() + position + 4) {
        fail("An escape \"\\u\" needs four hexadecimal digits.");
    }
    position += 4;
    return value;
}

double JsonParser::readNumber() {
    const std::size_t start = position;
    if (!atEnd() && peek() == '-') {
        ++position;
    }
    const std::size_t whole = skipDigits();
    if (whole == 0 || (whole > 1 && text[position - whole] == '0')) {
        position = start;
        fail("A value is expected: a number, a string, true, false, null, an array or an object.");
    }
    if (!atEnd() && peek() == '.') {
        ++position;
        if (skipDigits() == 0) {
            fail("A number needs digits after its decimal point.");
        }
    }
    if (!atEnd() && (peek() == 'e' || peek() == 'E')) {
        ++position;
        if (!atEnd() && (peek() == '+' || peek() == '-')) {
            ++position;
        }
        if (skipDigits() == 0) {
            fail("A number needs digits in its exponent.");
        }
    }

    // The text of the number follows the grammar of JSON, which the classic locale reads on every system the compiler runs on.
    double value = 0.0;
    std::istringstream stream(std::string(text.substr(start, position - start)));
    stream.imbue(std::locale::classic());
    stream >> std::noskipws >> value;
    if (stream.fail() || !stream.eof() || !std::isfinite(value)) {
        position = start;
        fail("The number does not fit a double.");
    }
    return value;
}

std::size_t JsonParser::skipDigits() noexcept {
    const std::size_t first = position;
    while (!atEnd() && peek() >= '0' && peek() <= '9') {
        ++position;
    }
    return position - first;
}

void JsonParser::readWord(std::string_view word) {
    if (text.substr(position, word.size()) != word) {
        fail("A value is expected: a number, a string, true, false, null, an array or an object.");
    }
    position += word.size();
}

void JsonParser::skipSpace() {
    while (!atEnd()) {
        const char character = peek();
        if (character == '\n') {
            ++line;
            lineStart = position + 1;
        } else if (character != ' ' && character != '\t' && character != '\r') {
            return;
        }
        ++position;
    }
}

bool JsonParser::atEnd() const noexcept {
    return position >= text.size();
}

char JsonParser::peek() const noexcept {
    return text[position];
}

int JsonParser::getColumn() const noexcept {
    return static_cast<int>(position - lineStart) + 1;
}

void JsonParser::fail(const std::string& message) const {
    throw CompileError(Diagnostic{.file = file, .line = line, .column = getColumn(), .message = message});
}

} // namespace haylen::shaderc
