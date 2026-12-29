#include "SpirvTranslator.hpp"

#include <stdexcept>

#include <spirv-tools/optimizer.hpp>

#include "FrameLowering.hpp"
#include "StageCompiler.hpp"
#include "StageText.hpp"
#include "TargetBindings.hpp"

namespace haylen::shaderc {

void SpirvTranslator::bind(Package::Code& code) {
    TargetBindings::assignSets(code);
}

std::string SpirvTranslator::translate(const Translation::Stage& stage, const Package::Code& view, bool sourceMap, Package::Function& function) {
    function.entry = "main";
    const std::vector<std::uint32_t> bound = TargetBindings::rebind(*stage.words, view);
    return encode(finish(bound, sourceMap));
}

std::string SpirvTranslator::restoreLines(std::string_view bytes, const std::vector<SpirvLines::Place>& places, const ShaderSource& source, const ShaderSource::Stage& stage) {
    const std::string text = StageText::describe(source, stage, FrameLowering::formOf(Package::Target::Spirv));
    return encode(SpirvLines::restore(decode(bytes), places, source, stage.location.file, text));
}

// The ids of a module follow its contents instead of the order glslang made them in, so the modules of the variants of a source repeat the same words wherever they hold the same code and their chunks compress together. The ids take their order from the names, so the names leave after them.
std::vector<std::uint32_t> SpirvTranslator::finish(const std::vector<std::uint32_t>& words, bool sourceMap) {
    spvtools::Optimizer optimizer(StageCompiler::getEnvironment(words));
    optimizer.RegisterPass(spvtools::CreateCanonicalizeIdsPass());
    if (!sourceMap) {
        optimizer.RegisterPass(spvtools::CreateStripDebugInfoPass());
    }
    std::vector<std::uint32_t> finished;
    if (!optimizer.Run(words.data(), words.size(), &finished)) {
        throw std::runtime_error("The optimizer of SPIR-V refused a stage that glslang compiled.");
    }
    return finished;
}

std::string SpirvTranslator::encode(const std::vector<std::uint32_t>& words) {
    // The bytes of every word go out from the lowest to the highest, whatever the order of the machine.
    std::string bytes;
    bytes.reserve(words.size() * 4);
    for (const std::uint32_t word : words) {
        for (int shift = 0; shift < 32; shift += 8) {
            bytes.push_back(static_cast<char>(static_cast<std::uint8_t>(word >> shift)));
        }
    }
    return bytes;
}

std::vector<std::uint32_t> SpirvTranslator::decode(std::string_view bytes) {
    std::vector<std::uint32_t> words(bytes.size() / 4, 0);
    for (std::size_t place = 0; place < bytes.size(); ++place) {
        words[place / 4] |= static_cast<std::uint32_t>(static_cast<std::uint8_t>(bytes[place])) << (place % 4 * 8);
    }
    return words;
}

} // namespace haylen::shaderc
