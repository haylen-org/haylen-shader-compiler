#include "haylen/shaderc/Package.hpp"

#include <algorithm>
#include <vector>

namespace haylen::shaderc {

const std::array<std::string_view, 3> Package::kStageNames = {"vertex", "fragment", "compute"};
const std::array<std::string_view, 2> Package::kKindNames = {"render", "compute"};
const std::array<std::string_view, 11> Package::kTargetNames = {"msl-macos", "msl-ios", "msl-ios-simulator", "hlsl5", "dxil", "glsl430", "glsl300es", "glsl310es", "wgsl", "spirv", "port"};
const std::array<std::string_view, 6> Package::kTextureTypeNames = {"2d", "2d_array", "3d", "cube", "cube_array", "2d_multisample"};
const std::array<std::string_view, 5> Package::kSampleTypeNames = {"float", "unfilterable_float", "depth", "sint", "uint"};
const std::array<std::string_view, 3> Package::kSamplerTypeNames = {"filtering", "nonfiltering", "comparison"};
const std::array<std::string_view, 3> Package::kAccessNames = {"read", "write", "read_write"};
const std::array<std::string_view, 13> Package::kImageFormatNames = {"rgba32f", "rgba16f", "r32f", "rgba8", "rgba8_snorm", "rgba32ui", "rgba16ui", "rgba8ui", "r32ui", "rgba32i", "rgba16i", "rgba8i", "r32i"};
const std::array<std::string_view, 3> Package::kRequirementNames = {"subgroups", "multiview", "tileread"};

Package::Function& Package::Code::getFunction(Stage stage) noexcept {
    switch (stage) {
    case Stage::Vertex:
        return vertex;
    case Stage::Fragment:
        return fragment;
    case Stage::Compute:
        break;
    }
    return compute;
}

const Package::Function& Package::Code::getFunction(Stage stage) const noexcept {
    switch (stage) {
    case Stage::Vertex:
        return vertex;
    case Stage::Fragment:
        return fragment;
    case Stage::Compute:
        break;
    }
    return compute;
}

std::string_view Package::stageName(Stage stage) noexcept {
    return kStageNames[static_cast<std::size_t>(stage)];
}

std::string_view Package::targetName(Target target) noexcept {
    return kTargetNames[static_cast<std::size_t>(target)];
}

std::string_view Package::textureTypeName(TextureType type) noexcept {
    return kTextureTypeNames[static_cast<std::size_t>(type)];
}

std::string_view Package::sampleTypeName(SampleType type) noexcept {
    return kSampleTypeNames[static_cast<std::size_t>(type)];
}

std::string_view Package::samplerTypeName(SamplerType type) noexcept {
    return kSamplerTypeNames[static_cast<std::size_t>(type)];
}

std::string_view Package::accessName(Access access) noexcept {
    return kAccessNames[static_cast<std::size_t>(access)];
}

std::string_view Package::imageFormatName(ImageFormat format) noexcept {
    return kImageFormatNames[static_cast<std::size_t>(format)];
}

std::string_view Package::requirementName(Requirement requirement) noexcept {
    return kRequirementNames[static_cast<std::size_t>(requirement)];
}

std::optional<Package::Target> Package::targetFromName(std::string_view value) noexcept {
    const std::optional<std::size_t> index = find(kTargetNames, value);
    return index ? std::optional(static_cast<Target>(*index)) : std::nullopt;
}

std::optional<Package::SampleType> Package::sampleTypeFromName(std::string_view value) noexcept {
    const std::optional<std::size_t> index = find(kSampleTypeNames, value);
    return index ? std::optional(static_cast<SampleType>(*index)) : std::nullopt;
}

std::optional<Package::SamplerType> Package::samplerTypeFromName(std::string_view value) noexcept {
    const std::optional<std::size_t> index = find(kSamplerTypeNames, value);
    return index ? std::optional(static_cast<SamplerType>(*index)) : std::nullopt;
}

std::optional<Package::ImageFormat> Package::imageFormatFromName(std::string_view value) noexcept {
    const std::optional<std::size_t> index = find(kImageFormatNames, value);
    return index ? std::optional(static_cast<ImageFormat>(*index)) : std::nullopt;
}

std::optional<Package::Requirement> Package::requirementFromName(std::string_view value) noexcept {
    const std::optional<std::size_t> index = find(kRequirementNames, value);
    return index ? std::optional(static_cast<Requirement>(*index)) : std::nullopt;
}

bool Package::isGlsl(Target target) noexcept {
    return target == Target::Glsl430 || target == Target::Glsl300es || target == Target::Glsl310es;
}

bool Package::readsStorageBuffers(Target target) noexcept {
    return target != Target::Glsl300es;
}

bool Package::specializes(Target target) noexcept {
    return target == Target::MslMacos || target == Target::MslIos || target == Target::MslIosSimulator || target == Target::Wgsl || target == Target::Spirv;
}

std::span<const Package::Stage> Package::stagesOf(Kind kind) noexcept {
    if (kind == Kind::Compute) {
        return kComputeStages;
    }
    return kRenderStages;
}

bool Package::runsCompute(Target target) noexcept {
    return target != Target::Glsl300es;
}

bool Package::hasRequirement(Target target, Requirement requirement) noexcept {
    switch (requirement) {
    case Requirement::Subgroups:
        return target != Target::Hlsl5 && !isGlsl(target);
    case Requirement::Multiview:
        return target != Target::Hlsl5 && target != Target::Wgsl;
    case Requirement::TileRead:
        break;
    }
    return target == Target::MslMacos || target == Target::MslIos || target == Target::MslIosSimulator || target == Target::Spirv;
}

bool Package::holdsItsTargets(const Program& program, std::span<const Target> targets) {
    if ((program.requirements >> kRequirementNames.size()) != 0) {
        return false;
    }
    std::vector<Target> running;
    for (const Target target : targets) {
        if (target != Target::Port && runs(program.kind, program.requirements, target)) {
            running.push_back(target);
        }
    }
    if (running.empty()) {
        return false;
    }
    const bool ported = program.targets.size() == running.size() + 1 && program.targets.back().target == Target::Port && std::ranges::find(targets, Target::Port) != targets.end();
    if (ported) {
        running.push_back(Target::Port);
    }
    return std::ranges::equal(program.targets, running, {}, &Code::target);
}

bool Package::runs(Kind kind, unsigned requirements, Target target) noexcept {
    if (kind == Kind::Compute && !runsCompute(target)) {
        return false;
    }
    for (std::size_t requirement = 0; requirement < kRequirementNames.size(); ++requirement) {
        const auto checked = static_cast<Requirement>(requirement);
        if ((requirements & requirementBit(checked)) != 0 && !hasRequirement(target, checked)) {
            return false;
        }
    }
    return true;
}

unsigned Package::stageBit(Stage stage) noexcept {
    return 1U << static_cast<unsigned>(stage);
}

unsigned Package::requirementBit(Requirement requirement) noexcept {
    return 1U << static_cast<unsigned>(requirement);
}

} // namespace haylen::shaderc
