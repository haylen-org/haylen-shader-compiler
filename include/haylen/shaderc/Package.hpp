#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "haylen/shaderc/PackedCode.hpp"

namespace haylen::shaderc {

// A compiled shader package: the features of its variants, the code of every stage for every target, each once, and every program with its key, its reflection and the code of each target, as `docs/format.md` describes.
struct Package {
    enum class Stage { Vertex, Fragment, Compute };
    // A render program pairs a vertex stage and a fragment stage, and a compute program runs one compute stage.
    enum class Kind { Render, Compute };
    // The target `Port` holds the code that the shader tool of a port of Haylen writes from the code of another target, which the compiler never translates itself.
    enum class Target { MslMacos, MslIos, MslIosSimulator, Hlsl5, Dxil, Glsl430, Glsl300es, Glsl310es, Wgsl, Spirv, Port };
    enum class TextureType { Texture2D, Texture2DArray, Texture3D, Cube, CubeArray, Texture2DMultisample };
    enum class SampleType { Float, UnfilterableFloat, Depth, Sint, Uint };
    enum class SamplerType { Filtering, Nonfiltering, Comparison };
    // How a stage uses a storage buffer or a storage image: it only reads it, only writes it, or reads and writes it.
    enum class Access { Read, Write, ReadWrite };
    // The formats of storage images that every graphics API with compute stages stores, by their names in GLSL.
    enum class ImageFormat { Rgba32f, Rgba16f, R32f, Rgba8, Rgba8Snorm, Rgba32ui, Rgba16ui, Rgba8ui, R32ui, Rgba32i, Rgba16i, Rgba8i, R32i };
    // What a program needs of a device beyond what every device does: the subgroup functions of its fragment or compute stage, the index of the view that its vertex stage draws in a pass of two views, or the colors that the attachments of the pass hold at the pixel that its fragment stage draws.
    enum class Requirement { Subgroups, Multiview, TileRead };

    struct Attribute {
        int location = 0;
        std::string name;
        std::string type;

        friend bool operator==(const Attribute&, const Attribute&) = default;
    };

    // A member of a uniform block or a storage buffer, with the number of elements of an array, 0 for the array without a size that ends a storage buffer, the bytes from one element to the next, 0 for a member that is no array, and whether the stage reads the member, or for a compute stage reads or writes it, once the code that changes no output of the stage is left out, so a renderer knows which values a program depends on.
    struct Member {
        std::string name;
        std::string type;
        int count = 1;
        int offset = 0;
        int stride = 0;
        bool read = false;

        friend bool operator==(const Member&, const Member&) = default;
    };

    // A uniform block, which one stage or both stages of a render program read, with the bit of each stage that reads it in `stages`, as `stageBit` gives it.
    struct Block {
        std::string name;
        unsigned stages = 0;
        int slot = 0;
        int size = 0;
        std::vector<Member> members;

        friend bool operator==(const Block&, const Block&) = default;
    };

    // A storage buffer, with the bytes of its members before the array without a size that may end it, the bytes of each element of that array, or 0 without one, and how its stage uses it, which is `Read` for every vertex and fragment stage.
    struct StorageBuffer {
        std::string name;
        Stage stage = Stage::Vertex;
        int slot = 0;
        int size = 0;
        int stride = 0;
        Access access = Access::Read;
        std::vector<Member> members;

        friend bool operator==(const StorageBuffer&, const StorageBuffer&) = default;
    };

    struct Texture {
        std::string name;
        Stage stage = Stage::Vertex;
        int slot = 0;
        TextureType type = TextureType::Texture2D;
        SampleType sampleType = SampleType::Float;

        friend bool operator==(const Texture&, const Texture&) = default;
    };

    struct Sampler {
        std::string name;
        Stage stage = Stage::Vertex;
        int slot = 0;
        SamplerType type = SamplerType::Filtering;

        friend bool operator==(const Sampler&, const Sampler&) = default;
    };

    // A storage image of a compute stage, whose type is `Texture2D`, `Texture2DArray` or `Texture3D`, and which the stage only writes or, in the formats `R32f`, `R32ui` and `R32i`, reads and writes.
    struct Image {
        std::string name;
        Stage stage = Stage::Compute;
        int slot = 0;
        TextureType type = TextureType::Texture2D;
        ImageFormat format = ImageFormat::Rgba8;
        Access access = Access::Write;

        friend bool operator==(const Image&, const Image&) = default;
    };

    // A color attachment of the pass that a fragment stage reads at the pixel it draws, by the place of the attachment among the color outputs of the pass, whose sample type is `Float`, `Sint` or `Uint`, and whether the stage reads the attachment sample by sample.
    struct TileInput {
        std::string name;
        int slot = 0;
        int attachment = 0;
        SampleType sampleType = SampleType::Float;
        bool multisampled = false;

        friend bool operator==(const TileInput&, const TileInput&) = default;
    };

    // A stream frame that a stage samples, by the slot of its texture. The targets that read its planes apart, every target but "spirv" and "wgsl", bind the texture of its luma or of its single plane at that slot and give the slot of the texture of its chroma and of its conversion block in `planes`, while "spirv" binds a combined image sampler that the device makes with the conversion of the frame and "wgsl" an external texture.
    struct Frame {
        struct Planes {
            int chroma = 0;
            int conversion = 0;

            friend bool operator==(const Planes&, const Planes&) = default;
        };

        std::string name;
        Stage stage = Stage::Fragment;
        int texture = 0;
        std::optional<Planes> planes;

        friend bool operator==(const Frame&, const Frame&) = default;
    };

    struct Pair {
        Stage stage = Stage::Vertex;
        int texture = 0;
        int sampler = 0;
        std::string name;

        friend bool operator==(const Pair&, const Pair&) = default;
    };

    // A feature of the variants of the package, whose place in the list is its bit in their keys, with the defines it compiles with, or with the boolean constant that the code reads, whose id in the targets that `specializes` names is that bit.
    struct Feature {
        std::string name;
        std::vector<std::string> defines;
        std::string constant;
    };

    // The bit of a switch in the masks of the constants, whose place is the id of its constant. The switches count down from the last bit, so they never meet the features, which count up from the first.
    [[nodiscard]] static constexpr std::uint64_t switchBit(std::size_t place) noexcept {
        return std::uint64_t{1} << (kMaxFeatures - 1 - place);
    }

    // What a `@property` tag says about a member of a uniform block or a texture for the inspectors and editors of materials: whether a vector is a color, the range of the numbers of a member, the names of the values of an integer, the unit of the numbers of a member and the group that the property shows in, each empty when the tag leaves it out.
    struct Property {
        struct Range {
            float minimum = 0.0F;
            float maximum = 0.0F;

            friend bool operator==(const Range&, const Range&) = default;
        };

        std::string name;
        bool color = false;
        std::optional<Range> range;
        std::vector<std::string> options;
        std::string unit;
        std::string group;

        friend bool operator==(const Property&, const Property&) = default;
    };

    // The code of a stage for one target: the text of a shading language or the bytes of a SPIR-V module, and what a compiler of a system made from that code when it was asked for: the Metal library of Metal code or the bytecode of HLSL.
    struct Source {
        Target target = Target::MslMacos;
        PackedCode code;
        std::vector<std::uint8_t> library;
    };

    // A stage of a program for one target: its source in the list of the package, its entry point and, for HLSL, its profile. A render program uses the vertex and fragment functions of its code and a compute program the compute function alone.
    struct Function {
        int source = 0;
        std::string entry;
        std::string profile;

        friend bool operator==(const Function&, const Function&) = default;
    };

    // The reflection of a program for one target: its vertex inputs, uniform blocks, storage buffers, textures, samplers, storage images, tile inputs, stream frames, the pairs that it samples with, its color outputs and the size of its workgroups, which is 0 in every dimension for a render program. The targets whose devices read storage buffers compile the stages with `HAYLEN_STORAGE_BUFFERS` defined and the others without it, so the reflection of a program may differ between them.
    struct Layout {
        std::vector<Attribute> attributes;
        std::vector<Block> blocks;
        std::vector<StorageBuffer> storageBuffers;
        std::vector<Texture> textures;
        std::vector<Sampler> samplers;
        std::vector<Image> images;
        std::vector<TileInput> tileInputs;
        std::vector<Frame> frames;
        std::vector<Pair> pairs;
        int outputs = 0;
        std::array<int, 3> workgroupSize{};

        friend bool operator==(const Layout&, const Layout&) = default;
    };

    // Where a target binds a uniform block, storage buffer, texture, sampler, storage image or tile input: the binding in its descriptor set, which only SPIR-V and WGSL tell apart.
    struct Binding {
        int set = 0;
        int binding = 0;

        friend bool operator==(const Binding&, const Binding&) = default;
    };

    // A program for one target, with its reflection, which the codes of the variants and of the targets with the same one share, and the binding of every uniform block, storage buffer, texture, sampler, storage image and tile input slot. The GLSL targets bind their uniform blocks by the names of the blocks instead, which `blockNames` holds for each slot.
    struct Code {
        Target target = Target::MslMacos;
        std::shared_ptr<const Layout> layout = std::make_shared<const Layout>();
        Function vertex;
        Function fragment;
        Function compute;
        std::map<int, Binding> blocks;
        std::map<int, Binding> storageBuffers;
        std::map<int, Binding> textures;
        std::map<int, Binding> samplers;
        std::map<int, Binding> images;
        std::map<int, Binding> tileInputs;
        std::map<int, std::string> blockNames;

        [[nodiscard]] Function& getFunction(Stage stage) noexcept;
        [[nodiscard]] const Function& getFunction(Stage stage) const noexcept;

        // Two codes with equal reflections are equal, whether or not they share one.
        friend bool operator==(const Code& first, const Code& second) {
            const bool sameLayout = first.layout == second.layout || *first.layout == *second.layout;
            const bool sameFunctions = first.vertex == second.vertex && first.fragment == second.fragment && first.compute == second.compute;
            const bool sameBuffers = first.blocks == second.blocks && first.storageBuffers == second.storageBuffers && first.blockNames == second.blockNames;
            const bool sameViews = first.textures == second.textures && first.samplers == second.samplers && first.images == second.images && first.tileInputs == second.tileInputs;
            return first.target == second.target && sameLayout && sameFunctions && sameBuffers && sameViews;
        }
    };

    // A program of the package: a variant of a program of the source, which `program` names, with the features that the bits of its key give, those of them that its name shows in `shown`, which `nameVariant` makes the name of, and the bit of each requirement of its stages in that variant in `requirements`, as `requirementBit` gives it. A program holds the code of every target of the package that runs its kind and has its requirements, as `holdsItsTargets` checks.
    struct Program {
        std::string name;
        std::string program;
        std::uint64_t key = 0;
        std::uint64_t shown = 0;
        Kind kind = Kind::Render;
        unsigned requirements = 0;
        std::vector<Code> targets;
    };

    // The first bytes of every package, and the version of the format, which grows with every change that an older reader cannot read.
    static constexpr std::array<char, 8> kMagic = {'h', 'a', 'y', 'l', 'e', 'n', 's', 'h'};
    static constexpr std::uint32_t kVersion = 19;
    static constexpr std::size_t kMaxFeatures = 64;
    static constexpr int kBlockSlots = 8;
    static constexpr int kStorageSlots = 8;
    static constexpr int kTextureSlots = 32;
    static constexpr int kSamplerSlots = 12;
    static constexpr int kImageSlots = 8;
    static constexpr int kTileInputSlots = 4;
    static constexpr std::array<Target, 10> kTargets = {Target::MslMacos, Target::MslIos, Target::MslIosSimulator, Target::Hlsl5, Target::Dxil, Target::Glsl430, Target::Glsl300es, Target::Glsl310es, Target::Wgsl, Target::Spirv};

    // The define of the targets whose devices read storage buffers in both stages, every target but "glsl300es".
    static constexpr std::string_view kStorageDefine = "HAYLEN_STORAGE_BUFFERS";
    static const std::array<std::string_view, 3> kStageNames;
    static const std::array<std::string_view, 2> kKindNames;
    static const std::array<std::string_view, 11> kTargetNames;
    static const std::array<std::string_view, 6> kTextureTypeNames;
    static const std::array<std::string_view, 5> kSampleTypeNames;
    static const std::array<std::string_view, 3> kSamplerTypeNames;
    static const std::array<std::string_view, 3> kAccessNames;
    static const std::array<std::string_view, 13> kImageFormatNames;
    static const std::array<std::string_view, 3> kRequirementNames;

    std::string name;
    std::vector<Feature> features;

    // The names of the switches of the source, the parts of its code that a device leaves out of a program as it makes it, in the targets that `specializes` names. Every other target holds the code with every part. The package has at most `kMaxFeatures` features and switches together.
    std::vector<std::string> switches;
    std::vector<Property> properties;

    // The bits of the features that the "@variants" lines of its own programs name, also of those whose variants the command left out, and of the attributes that its code reads although no variant takes them, so a renderer tells an attribute of the mesh that the source needs from one that it never looks at.
    std::uint64_t taken = 0;

    // The features that a material graph names in its `features`, or nothing for a graph without the list and for any other source.
    std::optional<std::vector<std::string>> graphFeatures;
    std::vector<Source> sources;
    std::vector<Program> programs;

    // The name of a variant: the name of its program followed by those of the features that it shows, in the order of the features and joined by underscores.
    template <typename Features> [[nodiscard]] static std::string nameVariant(std::string_view program, std::uint64_t shown, const Features& features) {
        std::string name(program);
        for (std::size_t feature = 0; feature < features.size(); ++feature) {
            if ((shown & (std::uint64_t{1} << feature)) != 0) {
                name += '_';
                name += features[feature].name;
            }
        }
        return name;
    }

    [[nodiscard]] static std::string_view stageName(Stage stage) noexcept;
    [[nodiscard]] static std::string_view targetName(Target target) noexcept;
    [[nodiscard]] static std::string_view textureTypeName(TextureType type) noexcept;
    [[nodiscard]] static std::string_view sampleTypeName(SampleType type) noexcept;
    [[nodiscard]] static std::string_view samplerTypeName(SamplerType type) noexcept;
    [[nodiscard]] static std::string_view accessName(Access access) noexcept;
    [[nodiscard]] static std::string_view imageFormatName(ImageFormat format) noexcept;
    [[nodiscard]] static std::string_view requirementName(Requirement requirement) noexcept;
    [[nodiscard]] static std::optional<Target> targetFromName(std::string_view value) noexcept;
    [[nodiscard]] static std::optional<SampleType> sampleTypeFromName(std::string_view value) noexcept;
    [[nodiscard]] static std::optional<SamplerType> samplerTypeFromName(std::string_view value) noexcept;
    [[nodiscard]] static std::optional<ImageFormat> imageFormatFromName(std::string_view value) noexcept;
    [[nodiscard]] static std::optional<Requirement> requirementFromName(std::string_view value) noexcept;
    [[nodiscard]] static bool isGlsl(Target target) noexcept;

    // Whether the devices of the target read storage buffers, so its stages compile with `HAYLEN_STORAGE_BUFFERS`.
    [[nodiscard]] static bool readsStorageBuffers(Target target) noexcept;

    // Whether the code of the target keeps the constants of the features of `@constant` as specialization constants, which a device sets when it makes a program, as SPIR-V, the function constants of Metal and the overrides of WGSL do, while the other targets compile the values of each variant into its code.
    [[nodiscard]] static bool specializes(Target target) noexcept;

    // The stages of the programs of a kind in their order, the vertex and the fragment stage of a render program or the compute stage of a compute program.
    [[nodiscard]] static std::span<const Stage> stagesOf(Kind kind) noexcept;

    // Whether the devices of the target run compute programs, every target but "glsl300es", whose OpenGL ES 3.0 and WebGL2 have no compute stage.
    [[nodiscard]] static bool runsCompute(Target target) noexcept;

    // Whether the language of the target has what the requirement needs: the subgroup functions, which shader model 5.0 and the GLSL targets lack, since few OpenGL drivers have them and the translation for OpenGL keeps only some of them, the view index of a pass of two views, which shader model 5.0 and WGSL lack, or the colors of the pass, which only Metal and SPIR-V read. A device of a target that has it may still lack it, which the device tells.
    [[nodiscard]] static bool hasRequirement(Target target, Requirement requirement) noexcept;

    // Whether the target runs a program of the kind with the requirements, which it does when its devices run the kind and its language has every requirement.
    [[nodiscard]] static bool runs(Kind kind, unsigned requirements, Target target) noexcept;

    // The targets of a program, those of the package that run it in their order, and the target `Port` after them when the target that the shader tool of the port reads runs it too.
    [[nodiscard]] static bool holdsItsTargets(const Program& program, std::span<const Target> targets);

    [[nodiscard]] static unsigned stageBit(Stage stage) noexcept;
    [[nodiscard]] static unsigned requirementBit(Requirement requirement) noexcept;

  private:
    static constexpr std::array<Stage, 2> kRenderStages = {Stage::Vertex, Stage::Fragment};
    static constexpr std::array<Stage, 1> kComputeStages = {Stage::Compute};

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
