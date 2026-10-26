#include "SpirvTranslator.hpp"

#include <utility>

#include "TargetBindings.hpp"

namespace haylen::shaderc {

Translation SpirvTranslator::translate(Package::Layout layout, const StageCompiler::Result& compiled) {
    Translation translation{.code = {.target = Package::Target::Spirv, .layout = std::move(layout)}};
    TargetBindings::assignSets(translation.code);
    translation.code.vertex.entry = "main";
    translation.code.fragment.entry = "main";
    translation.vertexSource = encode(TargetBindings::rebind(compiled.vertex, translation.code));
    translation.fragmentSource = encode(TargetBindings::rebind(compiled.fragment, translation.code));
    return translation;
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

} // namespace haylen::shaderc
