#include "DeclarationCodec.hpp"

#include <cstdint>
#include <optional>

namespace haylen::shaderc {

void DeclarationCodec::write(ByteWriter& writer, const Declarations& declarations) {
    writer.writeByte(static_cast<std::uint8_t>(declarations.stage));
    writeVariables(writer, declarations.inputs);
    writeVariables(writer, declarations.outputs);
    writer.writeCount(declarations.blocks.size(), 4);
    for (const Declarations::Block& block : declarations.blocks) {
        writer.writeString(block.name);
        writer.writeWord(static_cast<std::uint32_t>(block.binding));
        writeMembers(writer, block.members);
    }
    writer.writeCount(declarations.storageBuffers.size(), 4);
    for (const Declarations::StorageBuffer& buffer : declarations.storageBuffers) {
        writer.writeString(buffer.name);
        writer.writeWord(static_cast<std::uint32_t>(buffer.binding));
        writer.writeByte(static_cast<std::uint8_t>(buffer.access));
        writeMembers(writer, buffer.members);
    }
    writer.writeCount(declarations.textures.size(), 4);
    for (const Declarations::Texture& texture : declarations.textures) {
        writer.writeString(texture.name);
        writer.writeString(texture.glslType);
        writeOptional(writer, texture.type);
        writer.writeByte(static_cast<std::uint8_t>(texture.sampleType));
        writer.writeWord(static_cast<std::uint32_t>(texture.binding));
    }
    writer.writeCount(declarations.samplers.size(), 4);
    for (const Declarations::Sampler& sampler : declarations.samplers) {
        writer.writeString(sampler.name);
        writer.writeByte(sampler.shadow ? 1 : 0);
        writer.writeWord(static_cast<std::uint32_t>(sampler.binding));
    }
    writer.writeCount(declarations.images.size(), 4);
    for (const Declarations::Image& image : declarations.images) {
        writer.writeString(image.name);
        writer.writeString(image.glslType);
        writeOptional(writer, image.type);
        writer.writeString(image.format);
        writeOptional(writer, image.access);
        writer.writeWord(static_cast<std::uint32_t>(image.binding));
    }
    writer.writeCount(declarations.tileInputs.size(), 4);
    for (const Declarations::TileInput& input : declarations.tileInputs) {
        writer.writeString(input.name);
        writer.writeString(input.glslType);
        writeOptional(writer, input.sampleType);
        writer.writeWord(static_cast<std::uint32_t>(input.attachment));
        writer.writeByte(input.multisampled ? 1 : 0);
        writer.writeWord(static_cast<std::uint32_t>(input.binding));
    }
    for (const int size : declarations.workgroupSize) {
        writer.writeWord(static_cast<std::uint32_t>(size));
    }
    writer.writeByte(declarations.specializedWorkgroup ? 1 : 0);
}

Declarations DeclarationCodec::read(ByteReader& reader) {
    Declarations declarations{.stage = static_cast<Package::Stage>(reader.readByte())};
    declarations.inputs = readVariables(reader);
    declarations.outputs = readVariables(reader);
    for (std::uint32_t block = reader.readWord(); block > 0; --block) {
        Declarations::Block& read = declarations.blocks.emplace_back();
        read.name = reader.readString();
        read.binding = static_cast<int>(reader.readWord());
        read.members = readMembers(reader);
    }
    for (std::uint32_t buffer = reader.readWord(); buffer > 0; --buffer) {
        Declarations::StorageBuffer& read = declarations.storageBuffers.emplace_back();
        read.name = reader.readString();
        read.binding = static_cast<int>(reader.readWord());
        read.access = static_cast<Package::Access>(reader.readByte());
        read.members = readMembers(reader);
    }
    for (std::uint32_t texture = reader.readWord(); texture > 0; --texture) {
        Declarations::Texture& read = declarations.textures.emplace_back();
        read.name = reader.readString();
        read.glslType = reader.readString();
        read.type = readOptional<Package::TextureType>(reader);
        read.sampleType = static_cast<Package::SampleType>(reader.readByte());
        read.binding = static_cast<int>(reader.readWord());
    }
    for (std::uint32_t sampler = reader.readWord(); sampler > 0; --sampler) {
        Declarations::Sampler& read = declarations.samplers.emplace_back();
        read.name = reader.readString();
        read.shadow = reader.readByte() != 0;
        read.binding = static_cast<int>(reader.readWord());
    }
    for (std::uint32_t image = reader.readWord(); image > 0; --image) {
        Declarations::Image& read = declarations.images.emplace_back();
        read.name = reader.readString();
        read.glslType = reader.readString();
        read.type = readOptional<Package::TextureType>(reader);
        read.format = reader.readString();
        read.access = readOptional<Package::Access>(reader);
        read.binding = static_cast<int>(reader.readWord());
    }
    for (std::uint32_t input = reader.readWord(); input > 0; --input) {
        Declarations::TileInput& read = declarations.tileInputs.emplace_back();
        read.name = reader.readString();
        read.glslType = reader.readString();
        read.sampleType = readOptional<Package::SampleType>(reader);
        read.attachment = static_cast<int>(reader.readWord());
        read.multisampled = reader.readByte() != 0;
        read.binding = static_cast<int>(reader.readWord());
    }
    for (int& size : declarations.workgroupSize) {
        size = static_cast<int>(reader.readWord());
    }
    declarations.specializedWorkgroup = reader.readByte() != 0;
    return declarations;
}

void DeclarationCodec::writeVariables(ByteWriter& writer, const std::vector<Declarations::Variable>& variables) {
    writer.writeCount(variables.size(), 4);
    for (const Declarations::Variable& variable : variables) {
        writer.writeString(variable.name);
        writer.writeString(variable.type);
        writer.writeByte(variable.explicitLocation ? 1 : 0);
        writer.writeWord(static_cast<std::uint32_t>(variable.explicitLocation.value_or(0)));
        writer.writeWord(static_cast<std::uint32_t>(variable.locationSize));
    }
}

std::vector<Declarations::Variable> DeclarationCodec::readVariables(ByteReader& reader) {
    std::vector<Declarations::Variable> variables;
    for (std::uint32_t variable = reader.readWord(); variable > 0; --variable) {
        Declarations::Variable& read = variables.emplace_back();
        read.name = reader.readString();
        read.type = reader.readString();
        const bool located = reader.readByte() != 0;
        const auto location = static_cast<int>(reader.readWord());
        read.explicitLocation = located ? std::optional(location) : std::nullopt;
        read.locationSize = static_cast<int>(reader.readWord());
    }
    return variables;
}

void DeclarationCodec::writeMembers(ByteWriter& writer, const std::vector<Declarations::Member>& members) {
    writer.writeCount(members.size(), 4);
    for (const Declarations::Member& member : members) {
        writer.writeString(member.name);
        writer.writeString(member.type);
        writer.writeWord(static_cast<std::uint32_t>(member.count));
    }
}

std::vector<Declarations::Member> DeclarationCodec::readMembers(ByteReader& reader) {
    std::vector<Declarations::Member> members;
    for (std::uint32_t member = reader.readWord(); member > 0; --member) {
        Declarations::Member& read = members.emplace_back();
        read.name = reader.readString();
        read.type = reader.readString();
        read.count = static_cast<int>(reader.readWord());
    }
    return members;
}

} // namespace haylen::shaderc
