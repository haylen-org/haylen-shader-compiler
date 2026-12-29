#pragma once

#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "CompileJob.hpp"
#include "LayoutPool.hpp"
#include "LoopRewriter.hpp"
#include "ShaderSource.hpp"
#include "StageCode.hpp"
#include "StageCompiler.hpp"
#include "StageForm.hpp"
#include "StageFormChooser.hpp"
#include "StageMaker.hpp"
#include "StagePool.hpp"
#include "ThreadPool.hpp"
#include "TranslationPool.hpp"
#include "haylen/shaderc/Diagnostic.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// Compiles the jobs of a compilation to SPIR-V for the targets that run them. The jobs only say which form each of their stages takes, and every distinct code of the forms compiles once: the forms first declare what they hold, the stages of each job then link, and every form that a link gives an interface compiles with it. A fragment stage takes the interface of the first job that runs it while it declares itself, since most of its jobs link the same way, so it parses once.
class ProgramBuilder {
  public:
    // A job as some of its targets translate it: its layout, with the members that its stages read, and its stages in the stage pool.
    struct Program {
        std::shared_ptr<const Package::Layout> layout;
        std::vector<TranslationPool::Stage> stages;
    };

    // The programs of a job, and the place among them of the program of each target, `kNone` for a target that does not run the job.
    struct Built {
        static constexpr std::size_t kNone = static_cast<std::size_t>(-1);

        std::vector<Program> programs;
        std::vector<std::size_t> places;
    };

    ProgramBuilder(const ShaderSource& compiled, const std::vector<Package::Target>& compiledTargets, bool writesSourceMap, const StageMaker& stageMaker, StagePool& stagePool, ThreadPool& threadPool);

    // Returns the programs of every job. Throws `CompileError` with every error of the declarations and of the links of the jobs and with every tag that no declaration answers, or with every error of the SPIR-V.
    [[nodiscard]] std::vector<Built> build(const std::vector<CompileJob>& jobs);

  private:
    // The stages of a job in the forms that some of its targets take, by their numbers among the forms, whether the target "glsl300es" takes them, and the interfaces that the link gives them.
    struct Level {
        std::vector<std::size_t> forms;
        bool portable = false;
        std::vector<StageCompiler::Interface> interfaces;
    };

    // The levels of a job, and once they linked its programs by the numbers of the compilations of their stages, with the place among them of each target.
    struct Plan {
        std::vector<Level> levels;
        std::vector<std::vector<std::size_t>> programs;
        std::vector<std::size_t> places;
        std::vector<Diagnostic> errors;
    };

    // A stage in the pools.
    struct Pooled {
        TranslationPool::Stage stage;
        std::shared_ptr<const Package::Layout> layout;
    };

    // A form of a stage by its number, with its loops rewritten or not, with the interface that it compiles with, and what its compilation gives.
    struct Unit {
        std::size_t form = 0;
        bool rewritesLoops = false;
        StageCompiler::Interface assigned;
        Pooled made;
        std::vector<Diagnostic> errors;
    };

    // The stage that a form made while it declared itself, with the interface that it took.
    struct Early {
        StageCompiler::Interface assigned;
        Pooled made;
    };

    const ShaderSource& source;
    const std::vector<Package::Target>& targets;
    bool sourceMap = false;
    const StageMaker& maker;
    StagePool& stages;
    ThreadPool& pool;
    std::vector<StageForm> forms;
    std::map<StageForm, std::size_t> formNumbers;
    std::vector<StageCode> codes;
    std::vector<StageCompiler::Declared> declared;
    std::vector<std::optional<Early>> early;
    std::vector<Unit> units;
    std::map<std::tuple<std::size_t, bool, StageCompiler::Interface>, std::size_t> unitNumbers;
    LayoutPool parts;
    LayoutPool layouts;

    [[nodiscard]] Plan plan(const CompileJob& job, const StageFormChooser& chooser);
    [[nodiscard]] std::size_t addForm(const StageForm& form);
    void mergeForms(std::vector<Plan>& plans);
    void declare(const std::vector<Plan>& plans, const std::vector<CompileJob>& jobs);
    [[nodiscard]] std::optional<StageCompiler::Interface> predict(const CompileJob* job, const Level* level, const StageCompiler::Declared& fragment) const;
    void link(std::vector<Plan>& plans, const std::vector<CompileJob>& jobs);
    [[nodiscard]] std::vector<Diagnostic> linkPlans(std::vector<Plan>& plans, const std::vector<CompileJob>& jobs);
    void linkLevel(Level& level, const CompileJob& job, std::vector<Diagnostic>& errors) const;
    void addUnits(Plan& plan);
    [[nodiscard]] std::size_t addUnit(std::size_t form, bool rewritesLoops, const StageCompiler::Interface& assigned);
    void compileUnits();
    [[nodiscard]] Pooled add(const StageForm& form, const StageCode& code, StageMaker::Made made);
    [[nodiscard]] Built join(const Plan& plan);
    static void throwErrors(std::vector<Diagnostic> errors);
    [[nodiscard]] static bool rewritesLoops(Package::Target target, const LoopRewriter::Found& loops) noexcept;
};

} // namespace haylen::shaderc
