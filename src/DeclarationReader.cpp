#include "DeclarationReader.hpp"

#include <algorithm>
#include <format>
#include <map>

#include <glslang/MachineIndependent/localintermediate.h>

namespace haylen::shaderc {

// Finds the place of every declaration in the declaration nodes that a stage parsed with debug information holds, since the linker objects keep none.
class DeclarationReader::PlaceFinder : public glslang::TIntermTraverser {
  public:
    std::map<long long, glslang::TSourceLoc> places;

    bool visitVariableDecl(glslang::TVisit, glslang::TIntermVariableDecl* node) override {
        places.emplace(node->getDeclSymbol()->getId(), node->getLoc());
        return true;
    }
};

Declarations DeclarationReader::read(const glslang::TIntermediate& intermediate, const ShaderSource::Stage& stage, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    Declarations declarations{.stage = stage.kind};
    PlaceFinder finder;
    intermediate.getTreeRoot()->traverse(&finder);

    // The linker objects of glslang list every global of the stage in the order the source declares them.
    for (TIntermNode* node : intermediate.findLinkerObjects()->getSequence()) {
        const glslang::TIntermSymbol* symbol = node->getAsSymbolNode();
        if (symbol == nullptr) {
            continue;
        }

        const glslang::TType& type = symbol->getType();
        const glslang::TQualifier& qualifier = type.getQualifier();
        const std::string name = symbol->getName().c_str();
        const auto place = finder.places.find(symbol->getId());
        const ShaderSource::Location location = toLocation(place == finder.places.end() ? symbol->getLoc() : place->second, stage);
        switch (qualifier.storage) {
        case glslang::EvqVaryingIn:
        case glslang::EvqVaryingOut: {
            if (qualifier.builtIn != glslang::EbvNone || isBuiltInBlock(type)) {
                break;
            }
            if (type.getBasicType() == glslang::EbtBlock) {
                diagnostics.push_back(source.diagnose(location, std::format("Input and output blocks such as \"{}\" are not supported. Declare each input or output apart.", type.getTypeName().c_str())));
                break;
            }
            Declarations::Variable variable{
                .name = name,
                .type = typeName(type),
                .id = symbol->getId(),
                .location = location,
                .explicitLocation = qualifier.hasLocation() ? std::optional(static_cast<int>(qualifier.layoutLocation)) : std::nullopt,
                .locationSize = glslang::TIntermediate::computeTypeLocationSize(type, intermediate.getStage()),
            };
            (qualifier.storage == glslang::EvqVaryingIn ? declarations.inputs : declarations.outputs).push_back(std::move(variable));
            break;
        }
        case glslang::EvqUniform:
            readUniform(declarations, type, name, location, stage, source, diagnostics);
            break;
        case glslang::EvqBuffer:
            readStorage(declarations, type, location, stage, source, diagnostics);
            break;
        default:
            break;
        }
    }

    // A compute stage that declares no size of its workgroups has the size 1 in every dimension, as GLSL gives it.
    if (stage.kind == Package::Stage::Compute) {
        for (int dimension = 0; dimension < 3; ++dimension) {
            declarations.workgroupSize[static_cast<std::size_t>(dimension)] = static_cast<int>(intermediate.getLocalSize(dimension));
            declarations.specializedWorkgroup = declarations.specializedWorkgroup || intermediate.getLocalSizeSpecId(dimension) != glslang::TQualifier::layoutNotSet;
        }
    }
    return declarations;
}

void DeclarationReader::readStorage(Declarations& declarations, const glslang::TType& type, const ShaderSource::Location& location, const ShaderSource::Stage& stage, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    const glslang::TQualifier& qualifier = type.getQualifier();
    const std::string name = type.getTypeName().c_str();
    if (qualifier.hasSet() && qualifier.layoutSet != 0) {
        diagnostics.push_back(source.diagnose(location, std::format("The language has no descriptor sets, so \"{}\" cannot take \"set\". Remove it from its layout.", name)));
        return;
    }

    const Package::Access access = qualifier.isReadOnly() ? Package::Access::Read : qualifier.isWriteOnly() ? Package::Access::Write : Package::Access::ReadWrite;
    Declarations::StorageBuffer buffer{.name = name, .binding = static_cast<int>(qualifier.layoutBinding), .access = access, .location = location};
    for (const glslang::TTypeLoc& member : *type.getStruct()) {
        buffer.members.push_back(readMember(*member.type, toLocation(member.loc, stage)));
    }
    declarations.storageBuffers.push_back(std::move(buffer));
}

// A member of a block keeps the GLSL type of its elements and their count, 0 for an array without a size, and an array of arrays keeps its whole type, which the checks refuse.
Declarations::Member DeclarationReader::readMember(const glslang::TType& type, const ShaderSource::Location& location) {
    const bool array = type.isArray();
    const bool nested = array && type.getArraySizes()->getNumDims() > 1;
    const int count = !array ? 1 : type.isUnsizedArray() ? 0 : type.getOuterArraySize();
    return {.name = type.getFieldName().c_str(), .type = nested ? typeName(type) : elementName(type), .count = count, .location = location};
}

void DeclarationReader::readUniform(Declarations& declarations, const glslang::TType& type, const std::string& name, const ShaderSource::Location& location, const ShaderSource::Stage& stage, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    const glslang::TQualifier& qualifier = type.getQualifier();
    const std::string shown = type.getBasicType() == glslang::EbtBlock ? std::string(type.getTypeName().c_str()) : name;
    if (qualifier.hasSet() && qualifier.layoutSet != 0) {
        diagnostics.push_back(source.diagnose(location, std::format("The language has no descriptor sets, so \"{}\" cannot take \"set\". Remove it from its layout.", shown)));
        return;
    }
    const auto binding = static_cast<int>(qualifier.layoutBinding);

    if (type.getBasicType() == glslang::EbtBlock) {
        if (qualifier.isPushConstant()) {
            diagnostics.push_back(source.diagnose(location, std::format("Push constants such as \"{}\" are not supported. Declare a uniform block with a binding instead.", shown)));
            return;
        }
        Declarations::Block block{.name = shown, .binding = binding, .location = location};
        for (const glslang::TTypeLoc& member : *type.getStruct()) {
            block.members.push_back(readMember(*member.type, toLocation(member.loc, stage)));
        }
        declarations.blocks.push_back(std::move(block));
        return;
    }

    if (type.getBasicType() != glslang::EbtSampler) {
        return;
    }
    if (type.isArray()) {
        diagnostics.push_back(source.diagnose(location, std::format("Arrays of textures, samplers, storage images or tile inputs such as \"{}\" are not supported. Declare each one apart.", name)));
        return;
    }
    const glslang::TSampler& sampler = type.getSampler();
    if (sampler.isPureSampler()) {
        declarations.samplers.push_back({.name = name, .shadow = sampler.shadow, .binding = binding, .location = location});
    } else if (sampler.isCombined() && std::ranges::find(stage.frames, name, &ShaderSource::Frame::name) == stage.frames.end()) {
        diagnostics.push_back(source.diagnose(location, std::format("The combined texture sampler \"{}\" is not part of the language. Declare a texture and a sampler apart and combine them where the stage samples, such as \"texture(sampler2D(color_texture, color_sampler), uv)\".", name)));
    } else if (sampler.isSubpass()) {
        readTileInput(declarations, type, name, location);
    } else if (sampler.isImageClass()) {
        readImage(declarations, type, name, location);
    } else {
        const glslang::TBasicType basic = sampler.type;
        const bool known = basic == glslang::EbtFloat || basic == glslang::EbtInt || basic == glslang::EbtUint;

        // A stage reads the samples of a multisampled texture one by one and never filters them, so its floats are unfilterable.
        const Package::SampleType floats = sampler.isMultiSample() ? Package::SampleType::UnfilterableFloat : Package::SampleType::Float;
        declarations.textures.push_back({
            .name = name,
            .glslType = sampler.getString(),
            .type = known ? textureType(sampler) : std::nullopt,
            .sampleType = basic == glslang::EbtInt    ? Package::SampleType::Sint
                          : basic == glslang::EbtUint ? Package::SampleType::Uint
                                                      : floats,
            .binding = binding,
            .location = location,
        });
    }
}

// An image keeps the name of its format, `none` without one, and no access when it is `readonly`, which the checks refuse with the rest of what the language leaves out.
void DeclarationReader::readImage(Declarations& declarations, const glslang::TType& type, const std::string& name, const ShaderSource::Location& location) {
    const glslang::TQualifier& qualifier = type.getQualifier();
    const glslang::TSampler& sampler = type.getSampler();
    const glslang::TBasicType basic = sampler.type;
    const bool known = basic == glslang::EbtFloat || basic == glslang::EbtInt || basic == glslang::EbtUint;
    const std::optional<Package::Access> access = qualifier.isReadOnly() ? std::nullopt : std::optional(qualifier.isWriteOnly() ? Package::Access::Write : Package::Access::ReadWrite);
    declarations.images.push_back({
        .name = name,
        .glslType = sampler.getString(),
        .type = known && !sampler.isMultiSample() ? imageType(sampler) : std::nullopt,
        .format = glslang::TQualifier::getLayoutFormatString(qualifier.getFormat()),
        .access = access,
        .binding = static_cast<int>(qualifier.layoutBinding),
        .location = location,
    });
}

// The rules of Vulkan that glslang applies give every tile input its attachment.
void DeclarationReader::readTileInput(Declarations& declarations, const glslang::TType& type, const std::string& name, const ShaderSource::Location& location) {
    const glslang::TQualifier& qualifier = type.getQualifier();
    const glslang::TSampler& sampler = type.getSampler();
    const glslang::TBasicType basic = sampler.type;
    const bool known = basic == glslang::EbtFloat || basic == glslang::EbtInt || basic == glslang::EbtUint;
    const Package::SampleType read = basic == glslang::EbtInt ? Package::SampleType::Sint : basic == glslang::EbtUint ? Package::SampleType::Uint : Package::SampleType::Float;
    declarations.tileInputs.push_back({
        .name = name,
        .glslType = sampler.getString(),
        .sampleType = known ? std::optional(read) : std::nullopt,
        .attachment = static_cast<int>(qualifier.layoutAttachment),
        .multisampled = sampler.isMultiSample(),
        .binding = static_cast<int>(qualifier.layoutBinding),
        .location = location,
    });
}

ShaderSource::Location DeclarationReader::toLocation(const glslang::TSourceLoc& place, const ShaderSource::Stage& stage) {
    return stage.locate(place.line, place.column);
}

std::string DeclarationReader::typeName(const glslang::TType& type) {
    std::string name = elementName(type);
    if (type.isArray()) {
        const glslang::TArraySizes& sizes = *type.getArraySizes();
        for (int dimension = 0; dimension < sizes.getNumDims(); ++dimension) {
            name += std::format("[{}]", sizes.getDimSize(dimension));
        }
    }
    return name;
}

std::string DeclarationReader::elementName(const glslang::TType& type) {
    if (type.isStruct()) {
        return type.getTypeName().c_str();
    }

    std::string prefix;
    std::string scalar;
    switch (type.getBasicType()) {
    case glslang::EbtFloat:
        scalar = "float";
        break;
    case glslang::EbtDouble:
        prefix = "d";
        scalar = "double";
        break;
    case glslang::EbtInt:
        prefix = "i";
        scalar = "int";
        break;
    case glslang::EbtUint:
        prefix = "u";
        scalar = "uint";
        break;
    case glslang::EbtBool:
        prefix = "b";
        scalar = "bool";
        break;
    default:
        return type.getBasicTypeString().c_str();
    }

    if (type.isMatrix()) {
        const int columns = type.getMatrixCols();
        const int rows = type.getMatrixRows();
        return columns == rows ? std::format("{}mat{}", prefix, columns) : std::format("{}mat{}x{}", prefix, columns, rows);
    }
    if (type.isVector()) {
        return std::format("{}vec{}", prefix, type.getVectorSize());
    }
    return scalar;
}

std::optional<Package::TextureType> DeclarationReader::textureType(const glslang::TSampler& sampler) {
    if (sampler.isExternal() || sampler.isYuv()) {
        return std::nullopt;
    }
    if (sampler.isMultiSample()) {
        return sampler.dim == glslang::Esd2D && !sampler.isArrayed() ? std::optional(Package::TextureType::Texture2DMultisample) : std::nullopt;
    }
    switch (sampler.dim) {
    case glslang::Esd2D:
        return sampler.isArrayed() ? Package::TextureType::Texture2DArray : Package::TextureType::Texture2D;
    case glslang::Esd3D:
        return sampler.isArrayed() ? std::nullopt : std::optional(Package::TextureType::Texture3D);
    case glslang::EsdCube:
        return sampler.isArrayed() ? Package::TextureType::CubeArray : Package::TextureType::Cube;
    default:
        return std::nullopt;
    }
}

std::optional<Package::TextureType> DeclarationReader::imageType(const glslang::TSampler& sampler) {
    switch (sampler.dim) {
    case glslang::Esd2D:
        return sampler.isArrayed() ? Package::TextureType::Texture2DArray : Package::TextureType::Texture2D;
    case glslang::Esd3D:
        return Package::TextureType::Texture3D;
    default:
        return std::nullopt;
    }
}

bool DeclarationReader::isBuiltInBlock(const glslang::TType& type) {
    if (type.getBasicType() != glslang::EbtBlock || type.getStruct() == nullptr || type.getStruct()->empty()) {
        return false;
    }
    return type.getStruct()->front().type->getQualifier().builtIn != glslang::EbvNone;
}

} // namespace haylen::shaderc
