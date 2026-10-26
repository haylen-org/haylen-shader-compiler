#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace haylen::shaderc {

// A compiled shader package: the features of its variants, the code of every stage for every target, each once, and every program with its key, its reflection and the code of each target, as `docs/format.md` describes.
struct Package {
    enum class Stage { Vertex, Fragment };
    // The target `Port` holds the code that the shader tool of a port of Haylen writes from the code of another target, which the compiler never translates itself.
    enum class Target { MslMacos, MslIos, MslIosSimulator, Hlsl5, Glsl430, Glsl300es, Wgsl, Spirv, Port };
    enum class TextureType { Texture2D, Texture2DArray, Texture3D, Cube, CubeArray, Texture2DMultisample };
    enum class SampleType { Float, UnfilterableFloat, Depth, Sint, Uint };
    enum class SamplerType { Filtering, Nonfiltering, Comparison };

    struct Attribute {
        int location = 0;
        std::string name;
        std::string type;
    };

    struct Member {
        std::string name;
        std::string type;
        int count = 1;
        int offset = 0;
    };

    struct Block {
        std::string name;
        Stage stage = Stage::Vertex;
        int slot = 0;
        int size = 0;
        std::vector<Member> members;
    };

    struct Texture {
        std::string name;
        Stage stage = Stage::Vertex;
        int slot = 0;
        TextureType type = TextureType::Texture2D;
        SampleType sampleType = SampleType::Float;
    };

    struct Sampler {
        std::string name;
        Stage stage = Stage::Vertex;
        int slot = 0;
        SamplerType type = SamplerType::Filtering;
    };

    struct Pair {
        Stage stage = Stage::Vertex;
        int texture = 0;
        int sampler = 0;
        std::string name;
    };

    // A feature of the variants of the package, whose place in the list is its bit in their keys, with the defines it compiles with.
    struct Feature {
        std::string name;
        std::vector<std::string> defines;
    };

    // The code of a stage for one target: the text of a shading language or the bytes of a SPIR-V module, and the Metal library that the toolchain of Xcode compiled from Metal code when the compilation asked for one.
    struct Source {
        Target target = Target::MslMacos;
        std::string code;
        std::vector<std::uint8_t> library;
    };

    // A stage of a program for one target: its source in the list of the package, its entry point and, for HLSL, its profile.
    struct Function {
        int source = 0;
        std::string entry;
        std::string profile;
    };

    // Where a target binds a uniform block, texture or sampler: the binding in its descriptor set, which only SPIR-V and WGSL tell apart.
    struct Binding {
        int set = 0;
        int binding = 0;

        friend bool operator==(const Binding&, const Binding&) = default;
    };

    // A program for one target, with the binding of every uniform block, texture and sampler slot. The GLSL targets bind their uniform blocks by the names of the blocks instead, which `blockNames` holds for each slot.
    struct Code {
        Target target = Target::MslMacos;
        Function vertex;
        Function fragment;
        std::map<int, Binding> blocks;
        std::map<int, Binding> textures;
        std::map<int, Binding> samplers;
        std::map<int, std::string> blockNames;
    };

    // A program of the package: a variant of a program of the source, which `program` names, with the features that the bits of its key give.
    struct Program {
        std::string name;
        std::string program;
        std::uint64_t key = 0;
        std::vector<Attribute> attributes;
        std::vector<Block> blocks;
        std::vector<Texture> textures;
        std::vector<Sampler> samplers;
        std::vector<Pair> pairs;
        int outputs = 0;
        std::vector<Code> targets;
    };

    // The first bytes of every package, and the version of the format, which grows with every change that an older reader cannot read.
    static constexpr std::array<char, 8> kMagic = {'h', 'a', 'y', 'l', 'e', 'n', 's', 'h'};
    static constexpr std::uint32_t kVersion = 6;
    static constexpr std::size_t kMaxFeatures = 64;
    static constexpr int kBlockSlots = 8;
    static constexpr int kTextureSlots = 32;
    static constexpr int kSamplerSlots = 12;
    static constexpr std::array<Target, 8> kTargets = {Target::MslMacos, Target::MslIos, Target::MslIosSimulator, Target::Hlsl5, Target::Glsl430, Target::Glsl300es, Target::Wgsl, Target::Spirv};
    static const std::array<std::string_view, 2> kStageNames;
    static const std::array<std::string_view, 9> kTargetNames;
    static const std::array<std::string_view, 6> kTextureTypeNames;
    static const std::array<std::string_view, 5> kSampleTypeNames;
    static const std::array<std::string_view, 3> kSamplerTypeNames;

    std::string name;
    std::vector<Feature> features;
    std::vector<Source> sources;
    std::vector<Program> programs;

    [[nodiscard]] static std::string_view stageName(Stage stage) noexcept;
    [[nodiscard]] static std::string_view targetName(Target target) noexcept;
    [[nodiscard]] static std::string_view textureTypeName(TextureType type) noexcept;
    [[nodiscard]] static std::string_view sampleTypeName(SampleType type) noexcept;
    [[nodiscard]] static std::string_view samplerTypeName(SamplerType type) noexcept;
    [[nodiscard]] static std::optional<Target> targetFromName(std::string_view value) noexcept;
    [[nodiscard]] static std::optional<SampleType> sampleTypeFromName(std::string_view value) noexcept;
    [[nodiscard]] static std::optional<SamplerType> samplerTypeFromName(std::string_view value) noexcept;
    [[nodiscard]] static bool isGlsl(Target target) noexcept;

  private:
    template <std::size_t Count> [[nodiscard]] static std::optional<std::size_t> find(const std::array<std::string_view, Count>& names, std::string_view value) noexcept {
        for (std::size_t index = 0; index < Count; ++index) {
            if (names[index] == value) {
                return index;
            }
        }
        return std::nullopt;
    }
};

} // namespace haylen::shaderc
