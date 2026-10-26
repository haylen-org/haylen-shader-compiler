#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "ShaderSource.hpp"

namespace spirv_cross {
class Compiler;
struct SPIRType;
} // namespace spirv_cross

namespace haylen::shaderc {

// Counts the inputs of the fragment stage of a program as GLSL ES 3.00 packs them into rows of four components, the count that OpenGL ES 3.0 and WebGL2 guarantee 15 rows of. The vertex stage passes only the outputs that the fragment stage reads, so its own 16 rows never run out first.
class VaryingPacker {
  public:
    static constexpr int kFragmentInputRows = 15;

    // Fails a program whose fragment stage, of the SPIR-V words given, takes inputs of more rows than OpenGL ES 3.0 and WebGL2 guarantee. Throws `CompileError`.
    static void check(const std::string& name, const std::vector<std::uint32_t>& words, const ShaderSource& source, const ShaderSource::Program& program);

    // The rows that the inputs of a fragment stage take: the inputs it reads, the special inputs it reads and the flat value of the turn of clip space that the OpenGL devices of Haylen hand a fragment stage that reads `gl_FrontFacing`.
    [[nodiscard]] static int countRows(const std::vector<std::uint32_t>& fragment);

  private:
    // The order in which the rules pack the types: matrices of side 4, mat2, vec4, matrices of side 3, vec3, vec2 and scalars, the vectors by their components.
    static constexpr int kMat4Order = 0;
    static constexpr int kMat2Order = 1;
    static constexpr int kMat3Order = 3;
    static constexpr std::array<int, 4> kVectorOrders{6, 5, 4, 2};

    // A variable as the packing rules see it, after structures are flattened: the components of one of its rows, its rows, its place in the order of packing and whether it is flat.
    struct Variable {
        int columns = 1;
        int rows = 1;
        int order = 0;
        bool flat = false;
    };

    // The registers of the packing rules, where every row holds flat or smooth values but not both.
    struct Grid {
        enum class Kind : std::uint8_t { Empty, Smooth, Flat };

        std::vector<std::array<bool, 4>> cells;
        std::vector<Kind> kinds;
    };

    [[nodiscard]] static std::vector<Variable> collect(const std::vector<std::uint32_t>& fragment);
    static void flatten(const spirv_cross::Compiler& compiler, const spirv_cross::SPIRType& type, int count, bool flat, std::vector<Variable>& variables);
    [[nodiscard]] static Variable describe(const spirv_cross::SPIRType& type, int count, bool flat);
    [[nodiscard]] static bool fits(const std::vector<Variable>& variables, int rows);
    [[nodiscard]] static bool isFree(const Grid& grid, int top, int column, const Variable& variable);
    static void place(Grid& grid, int top, int column, const Variable& variable);
    [[nodiscard]] static bool placeVector(Grid& grid, const Variable& variable);
    [[nodiscard]] static bool placeScalar(Grid& grid, const Variable& variable);
};

} // namespace haylen::shaderc
