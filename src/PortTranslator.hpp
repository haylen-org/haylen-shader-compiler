#pragma once

#include <filesystem>

#include "ThreadPool.hpp"
#include "haylen/shaderc/Compiler.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// Gives every program of a package the target `port` through the shader tool of a port of Haylen, which writes the code of the device of the port from the code of another target, one stage at a time.
class PortTranslator {
  public:
    // Throws `std::runtime_error` with the output of the tool when it fails on a stage.
    static void translate(Package& package, const Compiler::PortTool& tool, ThreadPool& pool);
};

} // namespace haylen::shaderc
