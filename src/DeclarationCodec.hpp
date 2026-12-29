#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "ByteReader.hpp"
#include "ByteWriter.hpp"
#include "Declarations.hpp"

namespace haylen::shaderc {

// Writes the declarations of a stage for the stage cache, without their places, and reads them back.
class DeclarationCodec {
  public:
    static void write(ByteWriter& writer, const Declarations& declarations);

    // Throws `std::runtime_error` for bytes that end early.
    [[nodiscard]] static Declarations read(ByteReader& reader);

  private:
    // The byte of an enum that a declaration lacks, such as the type of a texture that the language does not support, which the checks of the link refuse.
    static constexpr std::uint8_t kNone = 0xff;

    template <typename Enum> static void writeOptional(ByteWriter& writer, std::optional<Enum> value) {
        writer.writeByte(value ? static_cast<std::uint8_t>(*value) : kNone);
    }

    template <typename Enum> [[nodiscard]] static std::optional<Enum> readOptional(ByteReader& reader) {
        const std::uint8_t value = reader.readByte();
        return value == kNone ? std::nullopt : std::optional(static_cast<Enum>(value));
    }

    static void writeVariables(ByteWriter& writer, const std::vector<Declarations::Variable>& variables);
    [[nodiscard]] static std::vector<Declarations::Variable> readVariables(ByteReader& reader);
    static void writeMembers(ByteWriter& writer, const std::vector<Declarations::Member>& members);
    [[nodiscard]] static std::vector<Declarations::Member> readMembers(ByteReader& reader);
};

} // namespace haylen::shaderc
