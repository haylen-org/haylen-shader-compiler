#include "DeclarationChecker.hpp"

#include <algorithm>
#include <format>

#include "Names.hpp"

namespace haylen::shaderc {

const std::array<std::string_view, 9> DeclarationChecker::kMemberTypes = {"float", "vec2", "vec3", "vec4", "int", "ivec2", "ivec3", "ivec4", "mat4"};
const std::array<std::string_view, 13> DeclarationChecker::kStorageMemberTypes = {"float", "vec2", "vec3", "vec4", "int", "ivec2", "ivec3", "ivec4", "uint", "uvec2", "uvec3", "uvec4", "mat4"};
const std::array<std::string_view, 6> DeclarationChecker::kTextureTypes = {"texture2D", "texture2DArray", "texture3D", "textureCube", "textureCubeArray", "texture2DMS"};
const std::array<std::string_view, 3> DeclarationChecker::kImageTypes = {"image2D", "image2DArray", "image3D"};
const std::array<std::string_view, 2> DeclarationChecker::kTileInputTypes = {"subpassInput", "subpassInputMS"};
const std::array<std::string_view, 3> DeclarationChecker::kReadWriteFormats = {"r32f", "r32ui", "r32i"};

void DeclarationChecker::check(const std::vector<const Declarations*>& stages, const ShaderSource::Program& program, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    Slots slots;
    const std::vector<std::size_t> indices = program.getStages();
    for (std::size_t index = 0; index < stages.size(); ++index) {
        checkStage(*stages[index], source.stages[indices[index]], source, slots, diagnostics);
    }

    // Every slot of a kind belongs to one declaration of the program, whichever stage declares it.
    checkSharedBlocks(slots.blocks, source, diagnostics);
    checkUnique("storage buffer", slots.storageBuffers, source, diagnostics);
    checkUnique("texture", slots.textures, source, diagnostics);
    checkUnique("sampler", slots.samplers, source, diagnostics);
    checkUnique("storage image", slots.images, source, diagnostics);
    checkUnique("tile input", slots.tileInputs, source, diagnostics);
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
            slots.blocks.push_back({.slot = block.binding, .name = block.name, .location = block.location, .stage = stage.kind, .members = describeMembers(block)});
        }
        checkBlock(block, source, diagnostics);
    }
    for (const Declarations::StorageBuffer& buffer : declarations.storageBuffers) {
        if (checkBinding("storage buffer", buffer.name, buffer.binding, Package::kStorageSlots, buffer.location, source, diagnostics)) {
            slots.storageBuffers.push_back({.slot = buffer.binding, .name = buffer.name, .location = buffer.location});
        }
        checkStorageBuffer(buffer, stage, source, diagnostics);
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
    for (const Declarations::Image& image : declarations.images) {
        if (stage.kind != Package::Stage::Compute) {
            diagnostics.push_back(source.diagnose(image.location, std::format("The {} stage \"{}\" declares the storage image \"{}\", but only compute stages write storage images.", Package::stageName(stage.kind), stage.name, image.name)));
            continue;
        }
        if (checkBinding("storage image", image.name, image.binding, Package::kImageSlots, image.location, source, diagnostics)) {
            slots.images.push_back({.slot = image.binding, .name = image.name, .location = image.location});
        }
        checkImage(image, stage, source, diagnostics);
    }
    for (const Declarations::TileInput& input : declarations.tileInputs) {
        if (stage.kind != Package::Stage::Fragment) {
            diagnostics.push_back(source.diagnose(input.location, std::format("The {} stage \"{}\" declares the tile input \"{}\", but only fragment stages read the colors of the pass.", Package::stageName(stage.kind), stage.name, input.name)));
            continue;
        }
        if (checkBinding("tile input", input.name, input.binding, Package::kTileInputSlots, input.location, source, diagnostics)) {
            slots.tileInputs.push_back({.slot = input.binding, .name = input.name, .location = input.location});
        }
        checkTileInput(input, source, diagnostics);
    }
    checkWorkgroup(declarations, stage, source, diagnostics);
    checkTags(declarations, stage, source, diagnostics);
}

void DeclarationChecker::checkBlock(const Declarations::Block& block, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    for (const Declarations::Member& member : block.members) {
        if (std::ranges::find(kMemberTypes, member.type) == kMemberTypes.end()) {
            diagnostics.push_back(source.diagnose(member.location, std::format("The member \"{}\" of the uniform block \"{}\" is a \"{}\", but members are {}.", member.name, block.name, member.type, Names::quoted(kMemberTypes, "or"))));
        }
    }
}

// Vertex and fragment stages of WebGPU and of OpenGL ES never write storage buffers, so they only read them and compute stages alone write them, and a structure as a member would hold a layout that the reflection cannot describe.
void DeclarationChecker::checkStorageBuffer(const Declarations::StorageBuffer& buffer, const ShaderSource::Stage& stage, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    if (stage.kind != Package::Stage::Compute && buffer.access != Package::Access::Read) {
        diagnostics.push_back(source.diagnose(buffer.location, std::format("The storage buffer \"{}\" is not \"readonly\", but vertex and fragment stages only read storage buffers. Declare it as \"readonly buffer {}\".", buffer.name, buffer.name)));
    }
    for (const Declarations::Member& member : buffer.members) {
        if (std::ranges::find(kStorageMemberTypes, member.type) == kStorageMemberTypes.end()) {
            diagnostics.push_back(source.diagnose(member.location, std::format("The member \"{}\" of the storage buffer \"{}\" is a \"{}\", but members are {}.", member.name, buffer.name, member.type, Names::quoted(kStorageMemberTypes, "or"))));
        }
    }
}

// A compute stage writes its storage images in the formats that every graphics API with compute stages stores, and reads them too only in the formats of one 32-bit channel, the formats that OpenGL ES 3.1, Direct3D 11 and WebGPU let a stage read and write.
void DeclarationChecker::checkImage(const Declarations::Image& image, const ShaderSource::Stage& stage, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    if (!image.type) {
        diagnostics.push_back(source.diagnose(image.location, std::format("The storage image \"{}\" is an \"{}\", but storage images are {}, with \"i\" or \"u\" in front for integers.", image.name, image.glslType, Names::quoted(kImageTypes, "or"))));
        return;
    }
    if (!Package::imageFormatFromName(image.format)) {
        const std::string declared = image.format == "none" ? std::string("no format") : std::format("the format \"{}\"", image.format);
        diagnostics.push_back(source.diagnose(image.location, std::format("The storage image \"{}\" has {}, but storage images take {} in their layout, such as \"layout(binding=0, rgba8) uniform writeonly image2D {};\".", image.name, declared, Names::quoted(Package::kImageFormatNames, "or"), image.name)));
        return;
    }
    if (!image.access) {
        diagnostics.push_back(source.diagnose(image.location, std::format("The storage image \"{}\" is \"readonly\", but the {} stage \"{}\" reads images as textures. Declare a texture and a sampler and read it with \"texelFetch\", or make the image \"writeonly\".", image.name, Package::stageName(stage.kind), stage.name)));
        return;
    }
    if (image.access == Package::Access::ReadWrite && std::ranges::find(kReadWriteFormats, image.format) == kReadWriteFormats.end()) {
        diagnostics.push_back(source.diagnose(image.location, std::format("The storage image \"{}\" is read and written, which every graphics API allows only in the formats {}, not \"{}\". Declare it as \"writeonly\", or give it one of those formats.", image.name, Names::quoted(kReadWriteFormats, "or"), image.format)));
    }
}

// A pass has at most as many color attachments as a program writes colors.
void DeclarationChecker::checkTileInput(const Declarations::TileInput& input, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    if (!input.sampleType) {
        diagnostics.push_back(source.diagnose(input.location, std::format("The tile input \"{}\" is a \"{}\", but tile inputs are {}, with \"i\" or \"u\" in front for integers.", input.name, input.glslType, Names::quoted(kTileInputTypes, "or"))));
    }
    if (input.attachment >= kMaxColorOutputs) {
        diagnostics.push_back(source.diagnose(input.location, std::format("The tile input \"{}\" reads the color attachment {}, but a pass has the color attachments 0 to {}.", input.name, input.attachment, kMaxColorOutputs - 1)));
    }
}

void DeclarationChecker::checkTileReads(const Declarations& declarations, unsigned requirements, const ShaderSource::Stage& stage, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    if ((requirements & Package::requirementBit(Package::Requirement::TileRead)) != 0) {
        return;
    }
    for (const Declarations::TileInput& input : declarations.tileInputs) {
        diagnostics.push_back(source.diagnose(input.location, std::format("The {} stage \"{}\" reads the tile input \"{}\", which only some devices have. Add \"@requires tileread\" to the stage, with the feature of the variants that read it when the others do not.", Package::stageName(stage.kind), stage.name, input.name)));
    }
}

// The workgroups of a compute stage take the sizes that every device runs, and a size that a specialization constant gives would differ between the targets that the package holds.
void DeclarationChecker::checkWorkgroup(const Declarations& declarations, const ShaderSource::Stage& stage, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    if (stage.kind != Package::Stage::Compute) {
        return;
    }
    if (declarations.specializedWorkgroup) {
        diagnostics.push_back(source.diagnose(stage.location, std::format("The compute stage \"{}\" takes the size of its workgroups from a specialization constant, but the size is part of the package. Declare it with numbers, such as \"layout(local_size_x = 8, local_size_y = 8) in;\".", stage.name)));
        return;
    }

    const std::array<int, 3>& size = declarations.workgroupSize;
    const bool fits = size[0] <= kMaxWorkgroupSize[0] && size[1] <= kMaxWorkgroupSize[1] && size[2] <= kMaxWorkgroupSize[2];
    const int invocations = size[0] * size[1] * size[2];
    if (!fits || invocations > kMaxWorkgroupInvocations) {
        const std::string message = std::format("The compute stage \"{}\" runs workgroups of {} by {} by {}, but a workgroup is at most {} by {} by {} and runs at most {} invocations, which OpenGL ES 3.1 and Vulkan guarantee every device.", stage.name, size[0], size[1], size[2], kMaxWorkgroupSize[0], kMaxWorkgroupSize[1], kMaxWorkgroupSize[2], kMaxWorkgroupInvocations);
        diagnostics.push_back(source.diagnose(stage.location, message));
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
void DeclarationChecker::checkPortable(const Declarations& declarations, const ShaderSource::Stage& stage, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    for (const Declarations::StorageBuffer& buffer : declarations.storageBuffers) {
        diagnostics.push_back(source.diagnose(buffer.location, std::format("The {} stage \"{}\" reads the storage buffer \"{}\", which the target \"glsl300es\" has none of. Declare it and the code that reads it inside \"#ifdef {}\", with other code for the targets without storage buffers.", Package::stageName(stage.kind), stage.name, buffer.name, Package::kStorageDefine)));
    }
}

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

// A uniform block at the slot of a block of the other stage is the same block, which both stages read, once both stages declare it with the same name and the same members, and every other block at a taken slot is an error.
void DeclarationChecker::checkSharedBlocks(const std::vector<Binding>& blocks, const ShaderSource& source, std::vector<Diagnostic>& diagnostics) {
    for (std::size_t index = 0; index < blocks.size(); ++index) {
        const Binding& block = blocks[index];
        for (std::size_t earlier = 0; earlier < index; ++earlier) {
            const Binding& taken = blocks[earlier];
            if (taken.slot != block.slot) {
                continue;
            }

            const std::string& file = source.files[static_cast<std::size_t>(taken.location.file)];
            if (taken.stage == block.stage) {
                diagnostics.push_back(source.diagnose(block.location, std::format("The uniform block \"{}\" binds to {}, which the uniform block \"{}\" at line {} of \"{}\" already takes.", block.name, block.slot, taken.name, taken.location.line, file)));
            } else if (taken.name != block.name || taken.members != block.members) {
                diagnostics.push_back(source.diagnose(block.location, std::format("The uniform block \"{}\" binds to {}, which the uniform block \"{}\" of the {} stage at line {} of \"{}\" takes with another name or other members. Both stages read one block at a slot, so declare it the same way in both, such as in a \"@block\" that both include.", block.name, block.slot, taken.name, Package::stageName(taken.stage), taken.location.line, file)));
            }
            break;
        }
    }
}

std::string DeclarationChecker::describeMembers(const Declarations::Block& block) {
    std::string members;
    for (const Declarations::Member& member : block.members) {
        members += std::format("{} {}[{}];", member.type, member.name, member.count);
    }
    return members;
}

} // namespace haylen::shaderc
