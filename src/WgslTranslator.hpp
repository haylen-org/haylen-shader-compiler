#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ShaderSource.hpp"
#include "SpirvPatcher.hpp"
#include "Translation.hpp"
#include "haylen/shaderc/Package.hpp"

namespace tint::core::ir {
class Module;
} // namespace tint::core::ir

namespace haylen::shaderc {

// Translates programs into WGSL with Tint, which reads the SPIR-V of every stage and writes WGSL. Uniform blocks bind in group 0 at their slots, and storage buffers, storage images, textures and samplers in group 1, the storage buffers 32, the storage images 40 and the samplers 64 after their slots. Derivatives are fine, as on the other graphics APIs, except the coarse forms of GLSL. Textures of the sample type `depth` are depth textures, and stream frames are external textures.
class WgslTranslator {
  public:
    // Sets up Tint for the process.
    static void initializeProcess();

    // Gives the code of a program the bindings of the target.
    static void bind(Package::Code& code);

    // Translates a stage of a program, whose code `Translation::view` gives, and returns its source with the entry point in the function. Throws `CompileError`.
    [[nodiscard]] static std::string translate(const Translation::Stage& stage, const Package::Code& view, Package::Function& function, const ShaderSource& source);

  private:
    static void makeFramesExternal(tint::core::ir::Module& module, const Package::Code& view);
};

} // namespace haylen::shaderc
