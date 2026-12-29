#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <spirv-tools/libspirv.h>

namespace haylen::shaderc {

// Rewrites the words of a SPIR-V module for the readers that take no binding remap and for the targets whose plain instructions differ from the ones of GLSL.
class SpirvPatcher {
  public:
    struct Binding {
        std::uint32_t set = 0;
        std::uint32_t binding = 0;

        friend bool operator==(const Binding&, const Binding&) = default;
    };

    // Returns the module with the descriptor set and the binding of every variable of the map replaced by the ones it gives.
    [[nodiscard]] static std::vector<std::uint32_t> rebind(std::vector<std::uint32_t> words, const std::map<std::uint32_t, Binding>& bindings);

    // Returns the module with "dFdx", "dFdy" and "fwidth" made fine, since the plain derivatives of Direct3D and WebGPU may be coarse while the other graphics APIs compute them for every pixel. The coarse forms stay coarse.
    [[nodiscard]] static std::vector<std::uint32_t> refineDerivatives(std::vector<std::uint32_t> words);

    // Returns the module with every fine fwidth written as the sum of the absolute fine derivatives, for HLSL, which has no fine fwidth.
    [[nodiscard]] static std::vector<std::uint32_t> expandFineWidths(const std::vector<std::uint32_t>& words);

    // Returns the module with the samples of multisampled images fetched from the images themselves, without the sampler that the GLSL source combines them with, for the reader of WGSL, which takes no sampled image of a multisampled image.
    [[nodiscard]] static std::vector<std::uint32_t> fetchMultisampledImages(const std::vector<std::uint32_t>& words);

    // Returns the module with the textures at the bindings made depth images, each with types of its own, so the reader of WGSL reads them as depth textures also where no sampler compares them.
    [[nodiscard]] static std::vector<std::uint32_t> markDepthImages(const std::vector<std::uint32_t>& words, const std::vector<Binding>& depthBindings);

    // Returns the module without the calls whose results nothing reads of functions that write no variable but their own, end no invocation and wait for no other, which change nothing. The translators of SPIRV-Cross leave such a call out of the code they write but keep the copies of its arguments, which the compilers of the graphics APIs warn about.
    [[nodiscard]] static std::vector<std::uint32_t> removeUnreadCalls(const std::vector<std::uint32_t>& words);

    // Returns the module without the global variables that the stage only writes, with their writes. The optimizer of SPIR-V keeps such a write while the stage calls a function that might read the variable, and the compilers of the graphics APIs warn about it.
    [[nodiscard]] static std::vector<std::uint32_t> removeUnreadVariables(const std::vector<std::uint32_t>& words);

    // Whether an instruction changes more than its result, such as the end of the invocation, a texel of an image or a value that other invocations share.
    [[nodiscard]] static bool changesOtherInvocations(std::uint32_t opcode) noexcept;

  private:
    // What a function changes besides its own variables: anything outside its parameters, or what its parameters point to.
    struct Effects {
        bool outside = false;
        bool parameters = false;
    };

    // A call that a function makes, and whether it passes the callee a pointer into a parameter of the function or into a variable outside the function.
    struct Call {
        std::uint32_t callee = 0;
        bool passesParameter = false;
        bool passesOutside = false;
    };

    // The variable that a pointer points into: a parameter of its function, or a variable of its storage class.
    struct Root {
        bool parameter = false;
        std::uint32_t storage = 0;
    };

    [[nodiscard]] static std::map<std::uint32_t, Effects> findEffects(const std::vector<std::uint32_t>& words);
    static void addWrite(Effects& effects, const std::map<std::uint32_t, Root>& roots, std::uint32_t pointer);
    // Calls the visitor for every id that an instruction reads, besides those of names, decorations and lines, with the opcode, the place of the word in the instruction and the id.
    static void forEachUse(const std::vector<std::uint32_t>& words, const std::function<void(std::uint32_t, std::size_t, std::uint32_t)>& visit);
    static spv_result_t visitInstruction(void* visitor, const spv_parsed_instruction_t* instruction);
    [[nodiscard]] static bool isAnnotation(std::uint32_t opcode) noexcept;

    static constexpr std::size_t kHeaderWords = 5;
    static constexpr std::size_t kBoundWord = 3;

    // The image type whose operands are the ones of the wanted declaration, whose result id it ignores.
    [[nodiscard]] static std::optional<std::uint32_t> findImageType(const std::vector<std::uint32_t>& words, const std::map<std::uint32_t, std::size_t>& imageTypes, const std::vector<std::uint32_t>& wanted);

    [[nodiscard]] static std::string readLiteral(const std::vector<std::uint32_t>& words, std::size_t position, std::size_t count);
    static void append(std::vector<std::uint32_t>& words, std::uint32_t opcode, std::initializer_list<std::uint32_t> operands);
};

} // namespace haylen::shaderc
