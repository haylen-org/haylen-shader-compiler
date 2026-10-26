#include "VaryingPacker.hpp"

#include <algorithm>
#include <format>
#include <tuple>

#include <spirv_cross.hpp>

#include "haylen/shaderc/CompileError.hpp"

namespace haylen::shaderc {

void VaryingPacker::check(const std::string& name, const StageCompiler::Result& compiled, const ShaderSource& source, const ShaderSource::Program& program) {
    const int rows = countRows(compiled.fragment);
    if (rows <= kFragmentInputRows) {
        return;
    }

    const ShaderSource::Stage& vertex = source.stages[program.vertex];
    const ShaderSource::Stage& fragment = source.stages[program.fragment];
    throw CompileError(source.diagnose(fragment.location, std::format("The program \"{}\" passes values from its vertex stage \"{}\" to its fragment stage \"{}\" that take {} rows of 4 components as GLSL ES 3.00 packs them, with the special inputs that the fragment stage reads, but OpenGL ES 3.0 and WebGL2 guarantee a fragment stage {} rows. Pass fewer values between the stages, or join small values into vectors.", name, vertex.name, fragment.name, rows, kFragmentInputRows)));
}

int VaryingPacker::countRows(const std::vector<std::uint32_t>& fragment) {
    // The rules pack by type, flat values before smooth ones, and the larger arrays of a type first.
    std::vector<Variable> variables = collect(fragment);
    std::ranges::stable_sort(variables, [](const Variable& left, const Variable& right) { return std::tuple(left.order, !left.flat, -left.rows) < std::tuple(right.order, !right.flat, -right.rows); });

    int total = 0;
    for (const Variable& variable : variables) {
        total += variable.rows;
    }
    for (int rows = 0; rows < total; ++rows) {
        if (fits(variables, rows)) {
            return rows;
        }
    }
    return total;
}

// The inputs and the special inputs that the fragment stage reads count, while the ones it declares without reading them do not.
std::vector<VaryingPacker::Variable> VaryingPacker::collect(const std::vector<std::uint32_t>& fragment) {
    const spirv_cross::Compiler compiler(fragment);
    const spirv_cross::ShaderResources resources = compiler.get_shader_resources(compiler.get_active_interface_variables());
    std::vector<Variable> variables;
    for (const spirv_cross::Resource& input : resources.stage_inputs) {
        flatten(compiler, compiler.get_type(input.type_id), 1, compiler.has_decoration(input.id, spv::DecorationFlat), variables);
    }

    for (const spirv_cross::BuiltInResource& special : resources.builtin_inputs) {
        if (special.builtin == spv::BuiltInFragCoord) {
            variables.push_back({.columns = 4, .order = kVectorOrders[3]});
        } else if (special.builtin == spv::BuiltInPointCoord) {
            variables.push_back({.columns = 2, .order = kVectorOrders[1]});
        } else if (special.builtin == spv::BuiltInFrontFacing) {
            // The face holds one value for the whole triangle, and the OpenGL devices of Haylen hand such a stage the turn of clip space in one more flat value.
            variables.push_back({.order = kVectorOrders[0], .flat = true});
            variables.push_back({.order = kVectorOrders[0], .flat = true});
        }
    }
    return variables;
}

// A structure counts as its members at global scope, and every element of an array of structures as members of its own.
void VaryingPacker::flatten(const spirv_cross::Compiler& compiler, const spirv_cross::SPIRType& type, int count, bool flat, std::vector<Variable>& variables) {
    int elements = count;
    for (const std::uint32_t size : type.array) {
        elements *= static_cast<int>(size);
    }

    if (type.basetype != spirv_cross::SPIRType::Struct) {
        variables.push_back(describe(type, elements, flat));
        return;
    }

    for (int element = 0; element < elements; ++element) {
        for (std::uint32_t member = 0; member < type.member_types.size(); ++member) {
            const bool memberFlat = flat || compiler.has_member_decoration(type.self, member, spv::DecorationFlat);
            flatten(compiler, compiler.get_type(type.member_types[member]), 1, memberFlat, variables);
        }
    }
}

// A matrix takes the space of the square matrix of its larger side, a mat2 two whole rows, and every element of an array a row of its own.
VaryingPacker::Variable VaryingPacker::describe(const spirv_cross::SPIRType& type, int count, bool flat) {
    if (type.columns > 1) {
        const int side = static_cast<int>(std::max(type.columns, type.vecsize));
        if (side == 2) {
            return {.columns = 4, .rows = 2 * count, .order = kMat2Order, .flat = flat};
        }
        if (side == 3) {
            return {.columns = 3, .rows = 3 * count, .order = kMat3Order, .flat = flat};
        }
        return {.columns = 4, .rows = 4 * count, .order = kMat4Order, .flat = flat};
    }

    const auto columns = static_cast<int>(type.vecsize);
    return {.columns = columns, .rows = count, .order = kVectorOrders.at(static_cast<std::size_t>(columns - 1)), .flat = flat};
}

bool VaryingPacker::fits(const std::vector<Variable>& variables, int rows) {
    Grid grid{.cells = std::vector<std::array<bool, 4>>(static_cast<std::size_t>(rows)), .kinds = std::vector<Grid::Kind>(static_cast<std::size_t>(rows), Grid::Kind::Empty)};
    return std::ranges::all_of(variables, [&grid](const Variable& variable) { return variable.columns == 1 ? placeScalar(grid, variable) : placeVector(grid, variable); });
}

// A space is free when none of its cells is taken and none of its rows holds values of the other interpolation.
bool VaryingPacker::isFree(const Grid& grid, int top, int column, const Variable& variable) {
    const auto rows = static_cast<int>(grid.cells.size());
    if (top < 0 || top + variable.rows > rows || column + variable.columns > 4) {
        return false;
    }

    const Grid::Kind kind = variable.flat ? Grid::Kind::Flat : Grid::Kind::Smooth;
    for (int row = top; row < top + variable.rows; ++row) {
        const auto index = static_cast<std::size_t>(row);
        if (grid.kinds[index] != Grid::Kind::Empty && grid.kinds[index] != kind) {
            return false;
        }
        for (int cell = column; cell < column + variable.columns; ++cell) {
            if (grid.cells[index][static_cast<std::size_t>(cell)]) {
                return false;
            }
        }
    }
    return true;
}

void VaryingPacker::place(Grid& grid, int top, int column, const Variable& variable) {
    for (int row = top; row < top + variable.rows; ++row) {
        const auto index = static_cast<std::size_t>(row);
        grid.kinds[index] = variable.flat ? Grid::Kind::Flat : Grid::Kind::Smooth;
        for (int cell = column; cell < column + variable.columns; ++cell) {
            grid.cells[index][static_cast<std::size_t>(cell)] = true;
        }
    }
}

// Vectors and matrices take successive rows from the first column, and a vector of 2 components that finds no rows there takes the highest rows where it fits, at the first or the third column.
bool VaryingPacker::placeVector(Grid& grid, const Variable& variable) {
    const auto rows = static_cast<int>(grid.cells.size());
    for (int top = 0; top + variable.rows <= rows; ++top) {
        if (isFree(grid, top, 0, variable)) {
            place(grid, top, 0, variable);
            return true;
        }
    }
    if (variable.columns != 2) {
        return false;
    }

    for (int top = rows - variable.rows; top >= 0; --top) {
        for (const int column : {0, 2}) {
            if (isFree(grid, top, column, variable)) {
                place(grid, top, column, variable);
                return true;
            }
        }
    }
    return false;
}

// A scalar or an array of scalars takes the column whose free run of rows that holds it is the smallest, at the lowest rows of that run.
bool VaryingPacker::placeScalar(Grid& grid, const Variable& variable) {
    const auto rows = static_cast<int>(grid.cells.size());
    int bestColumn = -1;
    int bestTop = 0;
    int bestSize = rows + 1;
    for (int column = 0; column < 4; ++column) {
        int top = 0;
        while (top < rows) {
            const Variable cell{.flat = variable.flat};
            if (!isFree(grid, top, column, cell)) {
                ++top;
                continue;
            }

            int end = top;
            while (end < rows && isFree(grid, end, column, cell)) {
                ++end;
            }
            const int size = end - top;
            if (size >= variable.rows && size < bestSize) {
                bestColumn = column;
                bestTop = top;
                bestSize = size;
            }
            top = end;
        }
    }

    if (bestColumn < 0) {
        return false;
    }
    place(grid, bestTop, bestColumn, variable);
    return true;
}

} // namespace haylen::shaderc
