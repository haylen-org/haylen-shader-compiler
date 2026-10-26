#include "DeclarationChecker.hpp"

#include <algorithm>
#include <format>

#include "Names.hpp"

namespace haylen::shaderc {

const std::array<std::string_view, 9> DeclarationChecker::kMemberTypes = {"float", "vec2", "vec3", "vec4", "int", "ivec2", "ivec3", "ivec4", "mat4"};
const std::array<std::string_view, 13> DeclarationChecker::kStorageMemberTypes = {"float", "vec2", "vec3", "vec4", "int", "ivec2", "ivec3", "ivec4", "uint", "uvec2", "uvec3", "uvec4", "mat4"};
const std::array<std::string_view, 6> DeclarationChecker::kTextureTypes = {"texture2D", "texture2DArray", "texture3D", "textureCube", "textureCubeArray", "texture2DMS"};

void DeclarationChecker::check(const Declarations& vertex, const Declarations& fragment, const ShaderSource::Program& program, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    Slots slots;
    checkStage(vertex, source.stages[program.vertex], source, slots, diagnostics);
    checkStage(fragment, source.stages[program.fragment], source, slots, diagnostics);

    // Every slot of a kind belongs to one declaration of the program, whichever stage declares it.
    checkUnique("uniform block", slots.blocks, source, diagnostics);
    checkUnique("storage buffer", slots.storageBuffers, source, diagnostics);
    checkUnique("texture", slots.textures, source, diagnostics);
    checkUnique("sampler", slots.samplers, source, diagnostics);
}

void DeclarationChecker::checkColorOutputs(const Declarations& fragment, const ShaderSource::Program& program, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    for (const Declarations::Variable& output : fragment.outputs) {
        if (output.assignedLocation + output.locationSize <= kMaxColorOutputs) {
            continue;
        }

        const std::string message = std::format("The program \"{}\" writes the color output \"{}\" up to location {} of its fragment stage \"{}\", but a program writes at most {} colors, at the locations 0 to {}, which OpenGL ES 3.0 and WebGL2 guarantee every device.", program.name, output.name, output.assignedLocation + output.locationSize - 1, source.stages[program.fragment].name, kMaxColorOutputs, kMaxColorOutputs - 1);
        diagnostics.push_back(source.diagnose(output.location, message));
    }
}

void DeclarationChecker::checkStage(const Declarations& declarations, const ShaderSource::Stage& stage, const ShaderSource& source, Slots& slots, std::vector<Diagnostic>& diagnostics) {
    for (const Declarations::Block& block : declarations.blocks) {
        if (checkBinding("uniform block", block.name, block.binding, Package::kBlockSlots, block.location, source, diagnostics)) {
            slots.blocks.push_back({.slot = block.binding, .name = block.name, .location = block.location});
        }
        checkBlock(block, source, diagnostics);
    }
    for (const Declarations::StorageBuffer& buffer : declarations.storageBuffers) {
        if (checkBinding("storage buffer", buffer.name, buffer.binding, Package::kStorageSlots, buffer.location, source, diagnostics)) {
            slots.storageBuffers.push_back({.slot = buffer.binding, .name = buffer.name, .location = buffer.location});
        }
        checkStorageBuffer(buffer, source, diagnostics);
    }
    for (const Declarations::Texture& texture : declarations.textures) {
        if (checkBinding("texture", texture.name, texture.binding, Package::kTextureSlots, texture.location, source, diagnostics)) {
            slots.textures.push_back({.slot = texture.binding, .name = texture.name, .location = texture.location});
        }
        if (!texture.type) {
            diagnostics.push_back(source.diagnose(texture.location, std::format("The texture \"{}\" is a \"{}\", but textures are {}, with \"i\" or \"u\" in front for integers.", texture.name, texture.glslType, Names::quoted(kTextureTypes, "or"))));
        }
    }
    for (const Declarations::Sampler& sampler : declarations.samplers) {
        if (checkBinding("sampler", sampler.name, sampler.binding, Package::kSamplerSlots, sampler.location, source, diagnostics)) {
            slots.samplers.push_back({.slot = sampler.binding, .name = sampler.name, .location = sampler.location});
        }
    }
    checkTags(declarations, stage, source, diagnostics);
}

void DeclarationChecker::checkBlock(const Declarations::Block& block, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    for (const Declarations::Member& member : block.members) {
        if (std::ranges::find(kMemberTypes, member.type) == kMemberTypes.end()) {
            diagnostics.push_back(source.diagnose(member.location, std::format("The member \"{}\" of the uniform block \"{}\" is a \"{}\", but members are {}.", member.name, block.name, member.type, Names::quoted(kMemberTypes, "or"))));
        }
    }
}

// Vertex and fragment stages of WebGPU and of OpenGL ES never write storage buffers, so the language reads them alone, and a structure as a member would hold a layout that the reflection cannot describe.
void DeclarationChecker::checkStorageBuffer(const Declarations::StorageBuffer& buffer, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    if (!buffer.readOnly) {
        diagnostics.push_back(source.diagnose(buffer.location, std::format("The storage buffer \"{}\" is not \"readonly\", but stages only read storage buffers. Declare it as \"readonly buffer {}\".", buffer.name, buffer.name)));
    }
    for (const Declarations::Member& member : buffer.members) {
        if (std::ranges::find(kStorageMemberTypes, member.type) == kStorageMemberTypes.end()) {
            diagnostics.push_back(source.diagnose(member.location, std::format("The member \"{}\" of the storage buffer \"{}\" is a \"{}\", but members are {}.", member.name, buffer.name, member.type, Names::quoted(kStorageMemberTypes, "or"))));
        }
    }
}

void DeclarationChecker::checkTags(const Declarations& declarations, const ShaderSource::Stage& stage, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    for (const ShaderSource::SampleTag& tag : stage.sampleTags) {
        const auto texture = std::ranges::find(declarations.textures, tag.texture, &Declarations::Texture::name);
        if (texture == declarations.textures.end() || !texture->type) {
            continue;
        }
        if (texture->type == Package::TextureType::Texture2DMultisample && texture->sampleType == Package::SampleType::UnfilterableFloat && tag.type != Package::SampleType::UnfilterableFloat) {
            diagnostics.push_back(source.diagnose(tag.location, std::format("The texture \"{}\" is multisampled, so a stage reads its samples without filtering and its sample type is \"unfilterable_float\", not \"{}\".", tag.texture, Package::sampleTypeName(tag.type))));
        } else if (texture->sampleType == Package::SampleType::Float && (tag.type == Package::SampleType::Sint || tag.type == Package::SampleType::Uint)) {
            diagnostics.push_back(source.diagnose(tag.location, std::format("The texture \"{}\" holds floats, so its sample type is \"float\", \"unfilterable_float\" or \"depth\", not \"{}\".", tag.texture, Package::sampleTypeName(tag.type))));
        } else if (texture->sampleType != Package::SampleType::Float && tag.type != texture->sampleType) {
            const bool signedType = texture->sampleType == Package::SampleType::Sint;
            diagnostics.push_back(source.diagnose(tag.location, std::format("The texture \"{}\" holds {} integers, so its sample type is \"{}\", not \"{}\".", tag.texture, signedType ? "signed" : "unsigned", Package::sampleTypeName(texture->sampleType), Package::sampleTypeName(tag.type))));
        }
    }

    for (const ShaderSource::SamplerTag& tag : stage.samplerTags) {
        const auto sampler = std::ranges::find(declarations.samplers, tag.sampler, &Declarations::Sampler::name);
        if (sampler == declarations.samplers.end()) {
            continue;
        }
        if (sampler->shadow && tag.type != Package::SamplerType::Comparison) {
            diagnostics.push_back(source.diagnose(tag.location, std::format("The sampler \"{}\" is a \"samplerShadow\", so its type is \"comparison\", not \"{}\".", tag.sampler, Package::samplerTypeName(tag.type))));
        } else if (!sampler->shadow && tag.type == Package::SamplerType::Comparison) {
            diagnostics.push_back(source.diagnose(tag.location, std::format("The sampler \"{}\" is a \"sampler\", so its type is \"filtering\" or \"nonfiltering\", not \"comparison\". Declare it as a \"samplerShadow\" to compare depths.", tag.sampler)));
        }
    }
}

// A property names a member of a uniform block that some variant of its stage compiles, whose type allows its attributes, or a texture of its stage, which takes a group alone.
void DeclarationChecker::checkProperty(const ShaderSource::PropertyTag& tag, const ShaderSource::Stage& stage, const std::map<std::string, std::string>& members, bool texture, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    const Package::Property& property = tag.property;
    const auto member = members.find(property.name);
    if (member == members.end() && !texture) {
        diagnostics.push_back(source.diagnose(tag.location, std::format("The {} stage \"{}\" declares no member of a uniform block and no texture named \"{}\" in any variant.", Package::stageName(stage.kind), stage.name, property.name)));
        return;
    }

    for (const auto& [attribute, location] : tag.attributes) {
        if (attribute == "group") {
            continue;
        }
        if (member == members.end()) {
            diagnostics.push_back(source.diagnose(location, std::format("The texture \"{}\" takes only the attribute \"group\", but the attribute \"{}\" describes the numbers of a member of a uniform block.", property.name, attribute)));
            continue;
        }

        const std::string& type = member->second;
        const bool vector = type == "vec3" || type == "vec4";
        const bool number = type != "mat4";
        if (attribute == "color" && !vector) {
            diagnostics.push_back(source.diagnose(location, std::format("The member \"{}\" is a \"{}\", but a color is a \"vec3\" or a \"vec4\".", property.name, type)));
        } else if (attribute == "options" && type != "int") {
            diagnostics.push_back(source.diagnose(location, std::format("The member \"{}\" is a \"{}\", but options name the values of an \"int\".", property.name, type)));
        } else if ((attribute == "range" || attribute == "unit") && !number) {
            diagnostics.push_back(source.diagnose(location, std::format("The member \"{}\" is a \"{}\", but the attribute \"{}\" describes a number or a vector of numbers.", property.name, type, attribute)));
        }
    }
}

bool DeclarationChecker::checkBinding(std::string_view kind, const std::string& name, int binding, int slots, const ShaderSource::Location& location, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    if (binding < slots) {
        return true;
    }
    diagnostics.push_back(source.diagnose(location, std::format("The {} \"{}\" binds to {}, but {}s bind from 0 to {}.", kind, name, binding, kind, slots - 1)));
    return false;
}

void DeclarationChecker::checkUnique(std::string_view kind, const std::vector<Binding>& bindings, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    for (std::size_t index = 0; index < bindings.size(); ++index) {
        const Binding& binding = bindings[index];
        for (std::size_t earlier = 0; earlier < index; ++earlier) {
            const Binding& taken = bindings[earlier];
            if (taken.slot == binding.slot) {
                const std::string& file = source.files[static_cast<std::size_t>(taken.location.file)];
                diagnostics.push_back(source.diagnose(binding.location, std::format("The {} \"{}\" binds to {}, which the {} \"{}\" at line {} of \"{}\" already takes.", kind, binding.name, binding.slot, kind, taken.name, taken.location.line, file)));
                break;
            }
        }
    }
}

} // namespace haylen::shaderc
