#include "TargetBindings.hpp"

#include <algorithm>
#include <array>

#include <spirv_cross.hpp>

#include "SpirvPatcher.hpp"

namespace haylen::shaderc {

void TargetBindings::assignCompact(Package::Code& code) {
    const Package::Layout& layout = *code.layout;
    std::array<int, Package::kStageNames.size()> buffers{};
    std::array<int, Package::kStageNames.size()> textures{};
    std::array<int, Package::kStageNames.size()> samplers{};
    for (const Package::Block& block : layout.blocks) {
        code.blocks[block.slot] = {.binding = takeShared(buffers, block.stages)};
    }
    for (const Package::StorageBuffer& buffer : layout.storageBuffers) {
        code.storageBuffers[buffer.slot] = {.binding = buffers[static_cast<std::size_t>(buffer.stage)]++};
    }
    for (const Package::Texture& texture : layout.textures) {
        code.textures[texture.slot] = {.binding = textures[static_cast<std::size_t>(texture.stage)]++};
    }
    for (const Package::Image& image : layout.images) {
        code.images[image.slot] = {.binding = textures[static_cast<std::size_t>(image.stage)]++};
    }
    for (const Package::TileInput& input : layout.tileInputs) {
        code.tileInputs[input.slot] = {.binding = input.attachment};
    }
    for (const Package::Sampler& sampler : layout.samplers) {
        code.samplers[sampler.slot] = {.binding = samplers[static_cast<std::size_t>(sampler.stage)]++};
    }
}

void TargetBindings::assignPerStage(Package::Code& code) {
    const Package::Layout& layout = *code.layout;
    std::array<int, Package::kStageNames.size()> blocks{};
    std::array<int, Package::kStageNames.size()> views{};
    for (const Package::Block& block : layout.blocks) {
        code.blocks[block.slot] = {.binding = takeShared(blocks, block.stages)};
    }
    for (const Package::StorageBuffer& buffer : layout.storageBuffers) {
        const bool read = buffer.access == Package::Access::Read;
        code.storageBuffers[buffer.slot] = {.binding = read ? kStorageOffset + buffer.slot : views[static_cast<std::size_t>(buffer.stage)]++};
    }
    for (const Package::Image& image : layout.images) {
        code.images[image.slot] = {.binding = views[static_cast<std::size_t>(image.stage)]++};
    }
    for (const Package::Texture& texture : layout.textures) {
        code.textures[texture.slot] = {.binding = texture.slot};
    }
    for (const Package::Sampler& sampler : layout.samplers) {
        code.samplers[sampler.slot] = {.binding = sampler.slot};
    }
}

// A block that both stages read takes one binding in both, the first that neither stage has given yet, so the bindings of the stages that share no block stay counted from 0.
int TargetBindings::takeShared(std::array<int, Package::kStageNames.size()>& next, unsigned stages) {
    int binding = 0;
    for (std::size_t stage = 0; stage < next.size(); ++stage) {
        if ((stages & Package::stageBit(static_cast<Package::Stage>(stage))) != 0) {
            binding = std::max(binding, next[stage]);
        }
    }
    for (std::size_t stage = 0; stage < next.size(); ++stage) {
        if ((stages & Package::stageBit(static_cast<Package::Stage>(stage))) != 0) {
            next[stage] = binding + 1;
        }
    }
    return binding;
}

void TargetBindings::assignSets(Package::Code& code) {
    const Package::Layout& layout = *code.layout;
    for (const Package::Block& block : layout.blocks) {
        code.blocks[block.slot] = {.set = kBlockSet, .binding = block.slot};
    }
    for (const Package::StorageBuffer& buffer : layout.storageBuffers) {
        code.storageBuffers[buffer.slot] = {.set = kResourceSet, .binding = kStorageOffset + buffer.slot};
    }
    for (const Package::Texture& texture : layout.textures) {
        code.textures[texture.slot] = {.set = kResourceSet, .binding = texture.slot};
    }
    for (const Package::Sampler& sampler : layout.samplers) {
        code.samplers[sampler.slot] = {.set = kResourceSet, .binding = kSamplerOffset + sampler.slot};
    }
    for (const Package::Image& image : layout.images) {
        code.images[image.slot] = {.set = kResourceSet, .binding = kImageOffset + image.slot};
    }
    for (const Package::TileInput& input : layout.tileInputs) {
        code.tileInputs[input.slot] = {.set = kResourceSet, .binding = kTileInputOffset + input.slot};
    }
}

void TargetBindings::apply(spirv_cross::Compiler& compiler, const Package::Code& code) {
    const spirv_cross::ShaderResources resources = compiler.get_shader_resources();
    // clang-format off
    const auto decorate = [&compiler](const spirv_cross::Resource& resource, const std::map<int, Package::Binding>& bindings) {
        const auto slot = static_cast<int>(compiler.get_decoration(resource.id, spv::DecorationBinding));
        compiler.set_decoration(resource.id, spv::DecorationBinding, static_cast<std::uint32_t>(bindings.at(slot).binding));
    };
    // clang-format on
    for (const spirv_cross::Resource& resource : resources.uniform_buffers) {
        decorate(resource, code.blocks);
    }
    for (const spirv_cross::Resource& resource : resources.storage_buffers) {
        decorate(resource, code.storageBuffers);
    }
    for (const spirv_cross::Resource& resource : resources.separate_images) {
        decorate(resource, code.textures);
    }
    for (const spirv_cross::Resource& resource : resources.sampled_images) {
        decorate(resource, code.textures);
    }
    for (const spirv_cross::Resource& resource : resources.separate_samplers) {
        decorate(resource, code.samplers);
    }
    for (const spirv_cross::Resource& resource : resources.storage_images) {
        decorate(resource, code.images);
    }
}

std::vector<std::uint32_t> TargetBindings::rebind(const std::vector<std::uint32_t>& words, const Package::Code& code) {
    const spirv_cross::Compiler reflection(words);
    const spirv_cross::ShaderResources resources = reflection.get_shader_resources();
    std::map<std::uint32_t, SpirvPatcher::Binding> bindings;
    // clang-format off
    const auto add = [&reflection, &bindings](const spirv_cross::Resource& resource, const std::map<int, Package::Binding>& slots) {
        const Package::Binding& binding = slots.at(static_cast<int>(reflection.get_decoration(resource.id, spv::DecorationBinding)));
        bindings[resource.id] = {.set = static_cast<std::uint32_t>(binding.set), .binding = static_cast<std::uint32_t>(binding.binding)};
    };
    // clang-format on
    for (const spirv_cross::Resource& resource : resources.uniform_buffers) {
        add(resource, code.blocks);
    }
    for (const spirv_cross::Resource& resource : resources.storage_buffers) {
        add(resource, code.storageBuffers);
    }
    for (const spirv_cross::Resource& resource : resources.separate_images) {
        add(resource, code.textures);
    }
    // The only combined image samplers of the language are the stream frames of the SPIR-V target.
    for (const spirv_cross::Resource& resource : resources.sampled_images) {
        add(resource, code.textures);
    }
    for (const spirv_cross::Resource& resource : resources.separate_samplers) {
        add(resource, code.samplers);
    }
    for (const spirv_cross::Resource& resource : resources.storage_images) {
        add(resource, code.images);
    }
    for (const spirv_cross::Resource& resource : resources.subpass_inputs) {
        add(resource, code.tileInputs);
    }
    return SpirvPatcher::rebind(words, bindings);
}

} // namespace haylen::shaderc
