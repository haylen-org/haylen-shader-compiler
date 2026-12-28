#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "ShaderSource.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// The global declarations of one stage in the order the source declares them, with the places that declare them. The rules of Vulkan that glslang applies give every uniform block, storage buffer, texture, sampler, storage image and tile input a binding.
struct Declarations {
    // An input or an output of the stage, whose location is the explicit one of the source or the one the compiler assigns.
    struct Variable {
        std::string name;
        std::string type;
        long long id = 0;
        ShaderSource::Location location;
        std::optional<int> explicitLocation;
        int locationSize = 1;
        int assignedLocation = 0;
    };

    // A member of a uniform block or a storage buffer with the GLSL type of its elements, which the checks compare with the types the language supports, and its count of elements, 0 for an array without a size.
    struct Member {
        std::string name;
        std::string type;
        int count = 1;
        ShaderSource::Location location;
    };

    struct Block {
        std::string name;
        int binding = 0;
        ShaderSource::Location location;
        std::vector<Member> members;
    };

    // A storage buffer, which the stage only reads when it is declared `readonly` and only writes when it is declared `writeonly`.
    struct StorageBuffer {
        std::string name;
        int binding = 0;
        Package::Access access = Package::Access::ReadWrite;
        ShaderSource::Location location;
        std::vector<Member> members;
    };

    // A texture, whose type is empty when the language does not support it, and the sample type that its declared type gives.
    struct Texture {
        std::string name;
        std::string glslType;
        std::optional<Package::TextureType> type;
        Package::SampleType sampleType = Package::SampleType::Float;
        int binding = 0;
        ShaderSource::Location location;
    };

    struct Sampler {
        std::string name;
        bool shadow = false;
        int binding = 0;
        ShaderSource::Location location;
    };

    // A storage image, whose type is empty when the language does not support it, with the name of its format in GLSL, `none` without one, and the access that its qualifiers give, empty for a `readonly` image.
    struct Image {
        std::string name;
        std::string glslType;
        std::optional<Package::TextureType> type;
        std::string format;
        std::optional<Package::Access> access;
        int binding = 0;
        ShaderSource::Location location;
    };

    // A color attachment of the pass that a fragment stage reads at the pixel it draws, whose sample type is empty when the language does not support it, by the `input_attachment_index` of its layout.
    struct TileInput {
        std::string name;
        std::string glslType;
        std::optional<Package::SampleType> sampleType;
        int attachment = 0;
        bool multisampled = false;
        int binding = 0;
        ShaderSource::Location location;
    };

    Package::Stage stage = Package::Stage::Vertex;
    std::vector<Variable> inputs;
    std::vector<Variable> outputs;
    std::vector<Block> blocks;
    std::vector<StorageBuffer> storageBuffers;
    std::vector<Texture> textures;
    std::vector<Sampler> samplers;
    std::vector<Image> images;
    std::vector<TileInput> tileInputs;

    // The size of the workgroups of a compute stage, which `layout(local_size_x = ...) in;` declares, 1 in every dimension it leaves out, and whether a dimension takes its size from a specialization constant.
    std::array<int, 3> workgroupSize{};
    bool specializedWorkgroup = false;
};

} // namespace haylen::shaderc
