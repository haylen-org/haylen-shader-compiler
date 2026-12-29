#pragma once

#include <cstdint>
#include <vector>

#include "CompileJob.hpp"
#include "ShaderSource.hpp"
#include "StageCode.hpp"
#include "StageCompiler.hpp"
#include "StageForm.hpp"
#include "StageMaker.hpp"
#include "ThreadPool.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// Finds the attributes of an "@attributes" tag that a shader reads although no variant of the package takes them, so a renderer tells a mesh whose attribute the shader needs from one whose attribute it never looks at. It compiles a few variants with the attributes up to SPIR-V, only to look at them, and walks back from what their fragment stage writes to the inputs of their vertex stage, so an attribute that the library only copies counts for nothing.
class AttributeFinder {
  public:
    AttributeFinder(const ShaderSource& compiled, const std::vector<Package::Target>& compiledTargets, const StageMaker& stageMaker, ThreadPool& threadPool);

    // Returns the bits of the attributes that the programs of the jobs read, besides the ones of `known` and the ones that a job of the program takes.
    [[nodiscard]] std::uint64_t find(const std::vector<CompileJob>& jobs, std::uint64_t known) const;

  private:
    // A variant to look at, with the attributes that it takes for it.
    struct Probe {
        const ShaderSource::Program* program = nullptr;
        std::uint64_t key = 0;
        std::uint64_t attributes = 0;
    };

    struct Stage {
        StageForm form;
        StageCode code;
        StageCompiler::Declared declared;
    };

    const ShaderSource& source;
    const std::vector<Package::Target>& targets;
    const StageMaker& maker;
    ThreadPool& pool;

    void addProbes(const ShaderSource::Program& program, const std::vector<CompileJob>& jobs, std::uint64_t known, std::vector<Probe>& probes) const;
    [[nodiscard]] std::uint64_t findTested(const ShaderSource::Program& program) const;
    [[nodiscard]] const Package::Target* findTarget(const ShaderSource::Program& program, std::uint64_t key) const;
    [[nodiscard]] std::uint64_t look(const Probe& probe) const;
    [[nodiscard]] Stage declare(std::size_t stage, std::uint64_t key, Package::Target target) const;
};

} // namespace haylen::shaderc
