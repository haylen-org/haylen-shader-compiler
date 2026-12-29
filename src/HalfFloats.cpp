#include "HalfFloats.hpp"

#include <stdexcept>

#include <spirv-tools/optimizer.hpp>
#include <spirv.hpp>

#include "StageCompiler.hpp"

namespace haylen::shaderc {

// The pass works on the results of instructions, so the values leave their variables and the functions join the entry point first. Otherwise every store and every call would turn a value back into 32 bits, which the Metal compiler keeps as conversions.
std::vector<std::uint32_t> HalfFloats::lower(const std::vector<std::uint32_t>& words) {
    if (!holdsRelaxedValues(words)) {
        return words;
    }

    spvtools::Optimizer optimizer(StageCompiler::getEnvironment(words));
    optimizer.RegisterPass(spvtools::CreateWrapOpKillPass());
    optimizer.RegisterPass(spvtools::CreateMergeReturnPass());
    optimizer.RegisterPass(spvtools::CreateInlineExhaustivePass());
    optimizer.RegisterPass(spvtools::CreateEliminateDeadFunctionsPass());
    optimizer.RegisterPass(spvtools::CreateScalarReplacementPass());
    optimizer.RegisterPass(spvtools::CreateLocalAccessChainConvertPass());
    optimizer.RegisterPass(spvtools::CreateLocalSingleBlockLoadStoreElimPass());
    optimizer.RegisterPass(spvtools::CreateLocalSingleStoreElimPass());
    optimizer.RegisterPass(spvtools::CreateLocalMultiStoreElimPass());
    optimizer.RegisterPass(spvtools::CreateConvertRelaxedToHalfPass());
    optimizer.RegisterPass(spvtools::CreateSimplificationPass());
    optimizer.RegisterPass(spvtools::CreateAggressiveDCEPass(true));
    std::vector<std::uint32_t> lowered;
    if (!optimizer.Run(words.data(), words.size(), &lowered)) {
        throw std::runtime_error("The optimizer of SPIR-V refused a stage with \"mediump\" values.");
    }
    return lowered;
}

bool HalfFloats::holdsRelaxedValues(const std::vector<std::uint32_t>& words) {
    for (std::size_t place = kHeaderWords; place < words.size(); place += words[place] >> 16U) {
        const bool decorates = (words[place] & 0xFFFFU) == spv::OpDecorate;
        if (decorates && words[place + 2] == spv::DecorationRelaxedPrecision) {
            return true;
        }
    }
    return false;
}

} // namespace haylen::shaderc
