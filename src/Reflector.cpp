#include "Reflector.hpp"

#include <algorithm>
#include <tuple>
#include <utility>

#include <spirv_cross.hpp>

namespace haylen::shaderc {

// The vertex inputs of a render program are its attributes and the outputs of its fragment stage its colors, while a compute program has neither and gives the size of its workgroups.
Package::Layout Reflector::reflect(const StageCompiler::Compiled& compiled, const std::vector<std::uint32_t>& trimmed, const StageForm& form, const ShaderSource& source) {
    Package::Layout reflected;
    const Declarations& declarations = compiled.declarations;
    if (declarations.stage == Package::Stage::Vertex) {
        for (const Declarations::Variable& input : declarations.inputs) {
            reflected.attributes.push_back({.location = input.assignedLocation, .name = input.name, .type = input.type});
        }
    }
    if (declarations.stage == Package::Stage::Fragment) {
        for (const Declarations::Variable& output : declarations.outputs) {
            reflected.outputs = std::max(reflected.outputs, output.assignedLocation + output.locationSize);
        }
    }
    if (declarations.stage == Package::Stage::Compute) {
        reflected.workgroupSize = declarations.workgroupSize;
    }
    reflectStage(reflected, compiled.words, declarations, source.stages[form.stage]);
    reflectPairs(reflected, trimmed, declarations.stage);
    reflectFrames(reflected, form.frames, declarations, source.stages[form.stage]);
    return reflected;
}

// Only one stage of a program gives attributes, outputs or a size of its workgroups, and a uniform block that both stages read is one block.
Package::Layout Reflector::join(const std::vector<const Package::Layout*>& stages) {
    Package::Layout joined;
    const auto append = [](auto& list, const auto& added) { list.insert(list.end(), added.begin(), added.end()); };
    for (const Package::Layout* stage : stages) {
        for (const Package::Block& block : stage->blocks) {
            const auto shared = std::ranges::find(joined.blocks, block.slot, &Package::Block::slot);
            if (shared == joined.blocks.end()) {
                joined.blocks.push_back(block);
            } else {
                shared->stages |= block.stages;
            }
        }
        append(joined.attributes, stage->attributes);
        append(joined.storageBuffers, stage->storageBuffers);
        append(joined.textures, stage->textures);
        append(joined.samplers, stage->samplers);
        append(joined.images, stage->images);
        append(joined.tileInputs, stage->tileInputs);
        append(joined.frames, stage->frames);
        append(joined.pairs, stage->pairs);
        joined.outputs = std::max(joined.outputs, stage->outputs);
        joined.workgroupSize = stage->workgroupSize;
    }

    std::ranges::sort(joined.attributes, {}, &Package::Attribute::location);
    std::ranges::sort(joined.blocks, {}, &Package::Block::slot);
    std::ranges::sort(joined.storageBuffers, {}, &Package::StorageBuffer::slot);
    std::ranges::sort(joined.textures, {}, &Package::Texture::slot);
    std::ranges::sort(joined.samplers, {}, &Package::Sampler::slot);
    std::ranges::sort(joined.images, {}, &Package::Image::slot);
    std::ranges::sort(joined.tileInputs, {}, &Package::TileInput::slot);
    std::ranges::sort(joined.frames, {}, &Package::Frame::texture);
    std::ranges::sort(joined.pairs, [](const Package::Pair& left, const Package::Pair& right) { return std::tuple(left.stage, left.texture, left.sampler) < std::tuple(right.stage, right.texture, right.sampler); });
    return joined;
}

// A frame is part of the variants that declare its texture, and the form of the target tells whether the texture of its chroma and its conversion block are part of them too.
void Reflector::reflectFrames(Package::Layout& reflected, FrameLowering::Form form, const Declarations& declarations, const ShaderSource::Stage& stage) {
    for (const ShaderSource::Frame& frame : stage.frames) {
        if (std::ranges::find(declarations.textures, frame.name, &Declarations::Texture::name) == declarations.textures.end()) {
            continue;
        }
        Package::Frame reflectedFrame{.name = frame.name, .stage = stage.kind, .texture = frame.texture};
        if (form == FrameLowering::Form::Planes) {
            reflectedFrame.planes = Package::Frame::Planes{.chroma = frame.chroma, .conversion = frame.conversion};
        }
        reflected.frames.push_back(std::move(reflectedFrame));
    }
}

void Reflector::markReads(Package::Layout& reflected, Package::Stage stage, const ReadFinder::Reads& reads) {
    for (const auto& [buffer, members] : reads.members) {
        std::vector<Package::Member>& marked = findMembers(reflected, stage, buffer.first, buffer.second);
        for (const std::uint32_t member : members) {
            marked[member].read = true;
        }
    }
}

// Every buffer that a stage reads is one that it declares, so it is in the layout, and a storage buffer is one of the stage, while a uniform block is shared by the stages that declare it.
std::vector<Package::Member>& Reflector::findMembers(Package::Layout& reflected, Package::Stage stage, bool storage, int slot) {
    if (storage) {
        const auto buffer = std::ranges::find_if(reflected.storageBuffers, [slot, stage](const Package::StorageBuffer& entry) { return entry.slot == slot && entry.stage == stage; });
        return buffer->members;
    }
    return std::ranges::find(reflected.blocks, slot, &Package::Block::slot)->members;
}

std::vector<Package::Member> Reflector::reflectMembers(const spirv_cross::Compiler& compiler, const spirv_cross::SPIRType& type, const std::vector<Declarations::Member>& members) {
    std::vector<Package::Member> reflected;
    for (std::size_t index = 0; index < members.size(); ++index) {
        const Declarations::Member& member = members[index];
        const auto place = static_cast<std::uint32_t>(index);
        const auto offset = static_cast<int>(compiler.type_struct_member_offset(type, place));
        const bool array = !compiler.get_type(type.member_types[index]).array.empty();
        const int stride = array ? static_cast<int>(compiler.type_struct_member_array_stride(type, place)) : 0;
        reflected.push_back({.name = member.name, .type = member.type, .count = member.count, .offset = offset, .stride = stride});
    }
    return reflected;
}

void Reflector::reflectStage(Package::Layout& reflected, const std::vector<std::uint32_t>& words, const Declarations& declarations, const ShaderSource::Stage& stage) {
    spirv_cross::Compiler compiler(words);
    const spirv_cross::ShaderResources resources = compiler.get_shader_resources();

    // The members keep the names and types of the source, and SPIR-V gives their std140 offsets and the size of the block, which takes whole vectors of 16 bytes.
    for (const spirv_cross::Resource& resource : resources.uniform_buffers) {
        const auto slot = static_cast<int>(compiler.get_decoration(resource.id, spv::DecorationBinding));
        const Declarations::Block& block = *std::ranges::find(declarations.blocks, slot, &Declarations::Block::binding);
        const spirv_cross::SPIRType& type = compiler.get_type(resource.base_type_id);
        const std::size_t size = (compiler.get_declared_struct_size(type) + 15) / 16 * 16;
        std::vector<Package::Member> members = reflectMembers(compiler, type, block.members);
        reflected.blocks.push_back({.name = block.name, .stages = Package::stageBit(stage.kind), .slot = slot, .size = static_cast<int>(size), .members = std::move(members)});
    }

    // The size of a storage buffer leaves out the array without a size that may end it, whose elements take the stride of that array, by the std430 rules.
    for (const spirv_cross::Resource& resource : resources.storage_buffers) {
        const auto slot = static_cast<int>(compiler.get_decoration(resource.id, spv::DecorationBinding));
        const Declarations::StorageBuffer& buffer = *std::ranges::find(declarations.storageBuffers, slot, &Declarations::StorageBuffer::binding);
        const spirv_cross::SPIRType& type = compiler.get_type(resource.base_type_id);
        std::vector<Package::Member> members = reflectMembers(compiler, type, buffer.members);
        const int stride = !members.empty() && members.back().count == 0 ? members.back().stride : 0;
        const auto size = static_cast<int>(compiler.get_declared_struct_size(type));
        reflected.storageBuffers.push_back({.name = buffer.name, .stage = stage.kind, .slot = slot, .size = size, .stride = stride, .access = buffer.access, .members = std::move(members)});
    }

    for (const Declarations::Texture& texture : declarations.textures) {
        const auto tag = std::ranges::find(stage.sampleTags, texture.name, &ShaderSource::SampleTag::texture);
        const Package::SampleType sampleType = tag == stage.sampleTags.end() ? texture.sampleType : tag->type;
        reflected.textures.push_back({.name = texture.name, .stage = stage.kind, .slot = texture.binding, .type = *texture.type, .sampleType = sampleType});
    }
    for (const Declarations::Sampler& sampler : declarations.samplers) {
        const auto tag = std::ranges::find(stage.samplerTags, sampler.name, &ShaderSource::SamplerTag::sampler);
        const Package::SamplerType declared = sampler.shadow ? Package::SamplerType::Comparison : Package::SamplerType::Filtering;
        reflected.samplers.push_back({.name = sampler.name, .stage = stage.kind, .slot = sampler.binding, .type = tag == stage.samplerTags.end() ? declared : tag->type});
    }

    for (const Declarations::Image& image : declarations.images) {
        reflected.images.push_back({.name = image.name, .stage = stage.kind, .slot = image.binding, .type = *image.type, .format = *Package::imageFormatFromName(image.format), .access = *image.access});
    }
    for (const Declarations::TileInput& input : declarations.tileInputs) {
        reflected.tileInputs.push_back({.name = input.name, .slot = input.binding, .attachment = input.attachment, .sampleType = *input.sampleType, .multisampled = input.multisampled});
    }
}

// The functions of the stage hand their textures and samplers on, so SPIRV-Cross follows their calls to the pairs that the code combines.
void Reflector::reflectPairs(Package::Layout& reflected, const std::vector<std::uint32_t>& trimmed, Package::Stage stage) {
    spirv_cross::Compiler compiler(trimmed);
    compiler.build_combined_image_samplers();
    for (const spirv_cross::CombinedImageSampler& combined : compiler.get_combined_image_samplers()) {
        const auto texture = static_cast<int>(compiler.get_decoration(combined.image_id, spv::DecorationBinding));
        const auto sampler = static_cast<int>(compiler.get_decoration(combined.sampler_id, spv::DecorationBinding));
        const std::string name = compiler.get_name(combined.image_id) + "_" + compiler.get_name(combined.sampler_id);
        reflected.pairs.push_back({.stage = stage, .texture = texture, .sampler = sampler, .name = name});
    }
}

} // namespace haylen::shaderc
