#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "JsonValue.hpp"
#include "haylen/shaderc/Diagnostic.hpp"

namespace haylen::shaderc {

// Reads a JSON document of RFC 8259 into values that keep their places. A document nests at most `kMaxDepth` arrays and objects.
class JsonParser {
  public:
    static constexpr int kMaxDepth = 64;

    // Throws `CompileError` with the place and the reason of the first mistake of the document, under the name of its file.
    [[nodiscard]] static JsonValue parse(std::string_view text, const std::string& file);

  private:
    std::string_view text;
    const std::string& file;
    std::size_t position = 0;
    int line = 1;
    std::size_t lineStart = 0;

    JsonParser(std::string_view value, const std::string& name);

    [[nodiscard]] JsonValue readValue(int depth);
    [[nodiscard]] JsonValue readObject(JsonValue value, int depth);
    [[nodiscard]] JsonValue readArray(JsonValue value, int depth);
    [[nodiscard]] std::string readString();
    [[nodiscard]] double readNumber();
    std::size_t skipDigits() noexcept;
    void readCodePoint(std::string& out);
    [[nodiscard]] unsigned readHex();
    void readWord(std::string_view word);
    void skipSpace();
    [[nodiscard]] bool atEnd() const noexcept;
    [[nodiscard]] char peek() const noexcept;
    [[nodiscard]] int getColumn() const noexcept;
    [[noreturn]] void fail(const std::string& message) const;
};

} // namespace haylen::shaderc
