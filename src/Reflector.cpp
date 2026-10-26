#include "Reflector.hpp"

#include <algorithm>
#include <stdexcept>
#include <tuple>
#include <utility>

#include <spirv-tools/optimizer.hpp>
#include <spirv_cross.hpp>

namespace haylen::shaderc {

Package::Layout Reflector::reflect(const StageCompiler::Result& compiled, const ShaderSource::Program& program, const ShaderSource& source) {
    Package::Layout reflected;
    for (const Declarations::Variable& input : compiled.vertexDeclarations.inputs) {
        reflected.attributes.push_back({.location = input.assignedLocation, .name = input.name, .type = input.type});
    }
    for (const Declarations::Variable& output : compiled.fragmentDeclarations.outputs) {
        reflected.outputs = std::max(reflected.outputs, output.assignedLocation + output.locationSize);
    }
    reflectStage(reflected, compiled.vertex, compiled.vertexDeclarations, source.stages[program.vertex]);
    reflectStage(reflected, compiled.fragment, compiled.fragmentDeclarations, source.stages[program.fragment]);

    std::ranges::sort(reflected.attributes, {}, &Package::Attribute::location);
    std::ranges::sort(reflected.blocks, {}, &Package::Block::slot);
    std::ranges::sort(reflected.storageBuffers, {}, &Package::StorageBuffer::slot);
    std::ranges::sort(reflected.textures, {}, &Package::Texture::slot);
    std::ranges::sort(reflected.samplers, {}, &Package::Sampler::slot);
    std::ranges::sort(reflected.pairs, [](const Package::Pair& left, const Package::Pair& right) { return std::tuple(left.stage, left.texture, left.sampler) < std::tuple(right.stage, right.texture, right.sampler); });
    return reflected;
}

std::vector<Package::Member> Reflector::reflectMembers(const spirv_cross::Compiler& compiler, const spirv_cross::SPIRType& type, const std::vector<Declarations::Member>& members, const std::set<std::uint32_t>& read) {
    std::vector<Package::Member> reflected;
    for (std::size_t index = 0; index < members.size(); ++index) {
        const Declarations::Member& member = members[index];
        const auto place = static_cast<std::uint32_t>(index);
        const auto offset = static_cast<int>(compiler.type_struct_member_offset(type, place));
        const bool array = !compiler.get_type(type.member_types[index]).array.empty();
        const int stride = array ? static_cast<int>(compiler.type_struct_member_array_stride(type, place)) : 0;
        reflected.push_back({.name = member.name, .type = member.type, .count = member.count, .offset = offset, .stride = stride, .read = read.contains(place)});
    }
    return reflected;
}

// The stage that the optimizer of SPIR-V inlined and cleared of the code that changes no output, which only tells what the stage reads, since every target translates the stage as glslang wrote it.
std::vector<std::uint32_t> Reflector::optimize(const std::vector<std::uint32_t>& words) {
    spvtools::Optimizer optimizer(SPV_ENV_VULKAN_1_0);
    optimizer.RegisterPerformancePasses();
    std::vector<std::uint32_t> optimized;
    if (!optimizer.Run(words.data(), words.size(), &optimized)) {
        throw std::runtime_error("The optimizer of SPIR-V refused a stage that glslang compiled.");
    }
    return optimized;
}

// The places of the members of the block or the storage buffer at the slot that the optimized stage reads, none where the optimizer left the whole block out.
std::set<std::uint32_t> Reflector::findReadMembers(const spirv_cross::Compiler& optimized, int slot, bool storage) {
    const spirv_cross::ShaderResources resources = optimized.get_shader_resources();
    const auto& kept = storage ? resources.storage_buffers : resources.uniform_buffers;
    std::set<std::uint32_t> read;
    for (const spirv_cross::Resource& resource : kept) {
        if (static_cast<int>(optimized.get_decoration(resource.id, spv::DecorationBinding)) != slot) {
            continue;
        }
        for (const spirv_cross::BufferRange& range : optimized.get_active_buffer_ranges(resource.id)) {
            read.insert(range.index);
        }
    }
    return read;
}

void Reflector::reflectStage(Package::Layout& reflected, const std::vector<std::uint32_t>& words, const Declarations& declarations, const ShaderSource::Stage& stage) {
    spirv_cross::Compiler compiler(words);
    const spirv_cross::ShaderResources resources = compiler.get_shader_resources();
    const spirv_cross::Compiler optimized(optimize(words));

    // The members keep the names and types of the source, and SPIR-V gives their std140 offsets and the size of the block, which takes whole vectors of 16 bytes.
    for (const spirv_cross::Resource& resource : resources.uniform_buffers) {
        const auto slot = static_cast<int>(compiler.get_decoration(resource.id, spv::DecorationBinding));
        const Declarations::Block& block = *std::ranges::find(declarations.blocks, slot, &Declarations::Block::binding);
        const spirv_cross::SPIRType& type = compiler.get_type(resource.base_type_id);
        const std::size_t size = (compiler.get_declared_struct_size(type) + 15) / 16 * 16;
        reflected.blocks.push_back({.name = block.name, .stage = stage.kind, .slot = slot, .size = static_cast<int>(size), .members = reflectMembers(compiler, type, block.members, findReadMembers(optimized, slot, false))});
    }

    // The size of a storage buffer leaves out the array without a size that may end it, whose elements take the stride of that array, by the std430 rules.
    for (const spirv_cross::Resource& resource : resources.storage_buffers) {
        const auto slot = static_cast<int>(compiler.get_decoration(resource.id, spv::DecorationBinding));
        const Declarations::StorageBuffer& buffer = *std::ranges::find(declarations.storageBuffers, slot, &Declarations::StorageBuffer::binding);
        const spirv_cross::SPIRType& type = compiler.get_type(resource.base_type_id);
        std::vector<Package::Member> members = reflectMembers(compiler, type, buffer.members, findReadMembers(optimized, slot, true));
        const int stride = !members.empty() && members.back().count == 0 ? members.back().stride : 0;
        reflected.storageBuffers.push_back({.name = buffer.name, .stage = stage.kind, .slot = slot, .size = static_cast<int>(compiler.get_declared_struct_size(type)), .stride = stride, .members = std::move(members)});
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

    compiler.build_combined_image_samplers();
    for (const spirv_cross::CombinedImageSampler& combined : compiler.get_combined_image_samplers()) {
        const auto texture = static_cast<int>(compiler.get_decoration(combined.image_id, spv::DecorationBinding));
        const auto sampler = static_cast<int>(compiler.get_decoration(combined.sampler_id, spv::DecorationBinding));
        const std::string name = compiler.get_name(combined.image_id) + "_" + compiler.get_name(combined.sampler_id);
        reflected.pairs.push_back({.stage = stage.kind, .texture = texture, .sampler = sampler, .name = name});
    }
}

} // namespace haylen::shaderc
