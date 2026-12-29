#include "ProgramBuilder.hpp"

#include <algorithm>
#include <unordered_map>
#include <utility>

#include "DeclarationChecker.hpp"
#include "ProgramLinker.hpp"
#include "Reflector.hpp"
#include "SpirvLines.hpp"
#include "TagChecker.hpp"
#include "haylen/shaderc/CompileError.hpp"

namespace haylen::shaderc {

ProgramBuilder::ProgramBuilder(const ShaderSource& compiled, const std::vector<Package::Target>& compiledTargets, bool writesSourceMap, const StageMaker& stageMaker, StagePool& stagePool, ThreadPool& threadPool) : source(compiled), targets(compiledTargets), sourceMap(writesSourceMap), maker(stageMaker), stages(stagePool), pool(threadPool) {}

// The forms and the compilations take their numbers one job after the other, so the numbers and the order of the errors never depend on the threads.
std::vector<ProgramBuilder::Built> ProgramBuilder::build(const std::vector<CompileJob>& jobs) {
    std::uint64_t taken = 0;
    for (const CompileJob& job : jobs) {
        taken |= job.key;
    }
    const StageFormChooser chooser(source, taken);
    std::vector<Plan> plans;
    plans.reserve(jobs.size());
    for (const CompileJob& job : jobs) {
        plans.push_back(plan(job, chooser));
    }
    mergeForms(plans);
    declare(plans, jobs);
    link(plans, jobs);
    compileUnits();

    std::vector<Built> built(jobs.size());
    pool.run(jobs.size(), [this, &built, &plans](std::size_t job) { built[job] = join(plans[job]); });
    return built;
}

// The targets of a job share a level while they give its stages the same forms.
ProgramBuilder::Plan ProgramBuilder::plan(const CompileJob& job, const StageFormChooser& chooser) {
    Plan planned{.places = std::vector<std::size_t>(targets.size(), Built::kNone)};
    for (std::size_t place = 0; place < targets.size(); ++place) {
        const Package::Target target = targets[place];
        if (!job.runs(target)) {
            continue;
        }

        std::vector<std::size_t> taken;
        for (const std::size_t stage : job.program->getStages()) {
            taken.push_back(addForm(chooser.choose(stage, job.key, target)));
        }
        auto level = std::ranges::find(planned.levels, taken, &Level::forms);
        if (level == planned.levels.end()) {
            level = planned.levels.insert(level, Level{.forms = std::move(taken)});
        }
        level->portable = level->portable || target == Package::Target::Glsl300es;
        planned.places[place] = static_cast<std::size_t>(level - planned.levels.begin());
    }
    return planned;
}

std::size_t ProgramBuilder::addForm(const StageForm& form) {
    const auto [found, added] = formNumbers.try_emplace(form, forms.size());
    if (added) {
        forms.push_back(form);
    }
    return found->second;
}

// The features that the code of a stage names in branches that others leave out give forms with the same code, which compile once. The forms that stay take new numbers in the order of the jobs.
void ProgramBuilder::mergeForms(std::vector<Plan>& plans) {
    std::vector<std::optional<StageCode>> found(forms.size());
    pool.run(forms.size(), [this, &found](std::size_t form) { found[form] = maker.preprocess(forms[form]); });

    std::vector<StageForm> kept;
    std::vector<std::size_t> numbers;
    std::unordered_multimap<std::size_t, std::size_t> numbersOfCodes;
    for (std::size_t form = 0; form < forms.size(); ++form) {
        const StageForm& taken = forms[form];
        const auto [first, last] = numbersOfCodes.equal_range(found[form]->hash());
        // clang-format off
        const auto same = std::find_if(first, last, [this, &kept, &taken, &code = *found[form]](const auto& entry) {
            const StageForm& other = kept[entry.second];
            return code.isWhole() && other.stage == taken.stage && other.requirements == taken.requirements && other.frames == taken.frames && codes[entry.second] == code;
        });
        // clang-format on
        if (same != last) {
            numbers.push_back(same->second);
            continue;
        }
        numbers.push_back(kept.size());
        numbersOfCodes.emplace(found[form]->hash(), kept.size());
        kept.push_back(taken);
        codes.push_back(std::move(*found[form]));
    }
    forms = std::move(kept);
    for (Plan& planned : plans) {
        for (Level& level : planned.levels) {
            std::ranges::transform(level.forms, level.forms.begin(), [&numbers](std::size_t form) { return numbers[form]; });
        }
    }
}

// The fragment stages declare themselves after the others, so each one can take the interface that the vertex stage of the first job which runs it gives.
void ProgramBuilder::declare(const std::vector<Plan>& plans, const std::vector<CompileJob>& jobs) {
    struct First {
        const CompileJob* job = nullptr;
        const Level* level = nullptr;
    };
    std::vector<First> firsts(forms.size());
    for (std::size_t job = 0; job < jobs.size(); ++job) {
        for (const Level& level : plans[job].levels) {
            for (const std::size_t form : level.forms) {
                if (firsts[form].job == nullptr) {
                    firsts[form] = {.job = &jobs[job], .level = &level};
                }
            }
        }
    }

    declared.resize(forms.size());
    early.resize(forms.size());
    for (const bool fragments : {false, true}) {
        std::vector<std::size_t> taken;
        for (std::size_t form = 0; form < forms.size(); ++form) {
            if ((source.stages[forms[form].stage].kind == Package::Stage::Fragment) == fragments) {
                taken.push_back(form);
            }
        }
        // clang-format off
        pool.run(taken.size(), [this, &taken, &firsts](std::size_t index) {
            const std::size_t form = taken[index];
            const First& first = firsts[form];
            std::optional<std::pair<StageCompiler::Interface, StageMaker::Made>> made;
            declared[form] = maker.declare(forms[form], codes[form], [this, &first](const StageCompiler::Declared& fragment) { return predict(first.job, first.level, fragment); }, made);
            if (made) {
                early[form] = Early{.assigned = std::move(made->first), .made = add(forms[form], codes[form], std::move(made->second))};
            }
        });
        // clang-format on
    }
}

// A compute stage has no interface, and a vertex stage waits for the inputs of its fragment stages.
std::optional<StageCompiler::Interface> ProgramBuilder::predict(const CompileJob* job, const Level* level, const StageCompiler::Declared& fragment) const {
    if (job->program->kind == Package::Kind::Compute) {
        return StageCompiler::Interface{};
    }
    if (fragment.declarations.stage == Package::Stage::Vertex) {
        return std::nullopt;
    }
    std::vector<Diagnostic> errors;
    const std::vector<StageCompiler::Interface> interfaces = ProgramLinker::link(*job->program, {&declared[level->forms.front()], &fragment}, source, errors);
    return errors.empty() ? std::optional(interfaces.back()) : std::nullopt;
}

// Links every level of every job by the declarations of its forms and numbers the compilations that the links ask for. The declarations of the cache name no places, so once an error needs them every form of the cache declares itself again.
void ProgramBuilder::link(std::vector<Plan>& plans, const std::vector<CompileJob>& jobs) {
    std::vector<Diagnostic> errors = linkPlans(plans, jobs);
    if (!errors.empty() && std::ranges::any_of(declared, &StageCompiler::Declared::kept)) {
        // clang-format off
        pool.run(forms.size(), [this](std::size_t form) {
            if (declared[form].kept) {
                declared[form] = maker.declareAgain(forms[form]);
            }
        });
        // clang-format on
        errors = linkPlans(plans, jobs);
    }
    throwErrors(std::move(errors));

    for (Plan& planned : plans) {
        addUnits(planned);
    }
}

std::vector<Diagnostic> ProgramBuilder::linkPlans(std::vector<Plan>& plans, const std::vector<CompileJob>& jobs) {
    // clang-format off
    pool.run(jobs.size(), [this, &plans, &jobs](std::size_t job) {
        plans[job].errors.clear();
        for (Level& level : plans[job].levels) {
            linkLevel(level, jobs[job], plans[job].errors);
        }
    });
    // clang-format on

    std::vector<Diagnostic> errors;
    for (const Plan& planned : plans) {
        errors.insert(errors.end(), planned.errors.begin(), planned.errors.end());
    }
    if (errors.empty()) {
        TagChecker tags(source);
        for (std::size_t form = 0; form < forms.size(); ++form) {
            tags.add(forms[form].stage, declared[form].declarations);
        }
        tags.check(errors);
    }
    return errors;
}

void ProgramBuilder::linkLevel(Level& level, const CompileJob& job, std::vector<Diagnostic>& errors) const {
    std::vector<const StageCompiler::Declared*> linked;
    for (const std::size_t form : level.forms) {
        linked.push_back(&declared[form]);
    }
    level.interfaces = ProgramLinker::link(*job.program, linked, source, errors);

    for (std::size_t place = 0; place < linked.size(); ++place) {
        const StageForm& form = forms[level.forms[place]];
        DeclarationChecker::checkTileReads(linked[place]->declarations, form.requirements, source.stages[form.stage], source, errors);
    }

    // A level that the target "glsl300es" compiles holds no storage buffer.
    if (level.portable && errors.empty()) {
        for (std::size_t place = 0; place < linked.size(); ++place) {
            DeclarationChecker::checkPortable(linked[place]->declarations, source.stages[forms[level.forms[place]].stage], source, errors);
        }
    }
}

// Gives each target the compilations of its level. A stage that leaves a loop with "continue" or "return" compiles once more with its loops rewritten for the targets of OpenGL ES, which declares the same.
void ProgramBuilder::addUnits(Plan& plan) {
    for (std::size_t place = 0; place < targets.size(); ++place) {
        if (plan.places[place] == Built::kNone) {
            continue;
        }

        const Level& level = plan.levels[plan.places[place]];
        std::vector<std::size_t> taken;
        for (std::size_t stage = 0; stage < level.forms.size(); ++stage) {
            const std::size_t form = level.forms[stage];
            taken.push_back(addUnit(form, rewritesLoops(targets[place], declared[form].loops), level.interfaces[stage]));
        }
        auto program = std::ranges::find(plan.programs, taken);
        if (program == plan.programs.end()) {
            program = plan.programs.insert(program, std::move(taken));
        }
        plan.places[place] = static_cast<std::size_t>(program - plan.programs.begin());
    }
    plan.levels.clear();
}

std::size_t ProgramBuilder::addUnit(std::size_t form, bool rewritesLoops, const StageCompiler::Interface& assigned) {
    const auto [found, added] = unitNumbers.try_emplace({form, rewritesLoops, assigned}, units.size());
    if (added) {
        units.push_back({.form = form, .rewritesLoops = rewritesLoops, .assigned = assigned});
    }
    return found->second;
}

void ProgramBuilder::compileUnits() {
    // clang-format off
    pool.run(units.size(), [this](std::size_t number) {
        Unit& unit = units[number];
        const std::optional<Early>& ready = early[unit.form];
        if (ready && !unit.rewritesLoops && ready->assigned == unit.assigned) {
            unit.made = ready->made;
            return;
        }

        StageForm form = forms[unit.form];
        form.rewritesLoops = unit.rewritesLoops;
        try {
            unit.made = add(form, codes[unit.form], maker.make(form, codes[unit.form], unit.assigned));
        } catch (const CompileError& error) {
            unit.errors = error.getDiagnostics();
        }
    });
    // clang-format on

    std::vector<Diagnostic> errors;
    for (const Unit& unit : units) {
        errors.insert(errors.end(), unit.errors.begin(), unit.errors.end());
    }
    throwErrors(std::move(errors));
}

// The lines of the code take their places in the source before the stage joins the pool, so stages that only differ in them stay apart where a target names its lines.
ProgramBuilder::Pooled ProgramBuilder::add(const StageForm& form, const StageCode& code, StageMaker::Made made) {
    StagePool::Code pooled{.words = std::move(made.words)};
    if (sourceMap) {
        const std::vector<int> lines = code.readLines();
        const ShaderSource::Stage& stage = source.stages[form.stage];
        // clang-format off
        pooled.places = SpirvLines::gather(pooled.words, [&lines, &stage](int number) {
            const ShaderSource::Location location = stage.locate(lines[static_cast<std::size_t>(number - 1)]);
            return SpirvLines::Place{.file = location.file, .line = location.line};
        });
        // clang-format on
    }
    const std::size_t number = stages.add(pooled, std::move(made.reads));
    return {.stage = {.place = form.stage, .number = number, .requirements = form.requirements}, .layout = parts.add(std::move(made.layout))};
}

// Joins the layouts of the stages of each program and marks the members that the stages read.
ProgramBuilder::Built ProgramBuilder::join(const Plan& plan) {
    Built built{.places = plan.places};
    for (const std::vector<std::size_t>& taken : plan.programs) {
        Program program;
        std::vector<const Package::Layout*> stageLayouts;
        for (const std::size_t unit : taken) {
            program.stages.push_back(units[unit].made.stage);
            stageLayouts.push_back(units[unit].made.layout.get());
        }
        Package::Layout layout = Reflector::join(stageLayouts);
        for (const TranslationPool::Stage& stage : program.stages) {
            Reflector::markReads(layout, source.stages[stage.place].kind, stages.getReads(stage.number));
        }
        program.layout = layouts.add(std::move(layout));
        built.programs.push_back(std::move(program));
    }
    return built;
}

void ProgramBuilder::throwErrors(std::vector<Diagnostic> errors) {
    if (!errors.empty()) {
        throw CompileError(std::move(errors));
    }
}

bool ProgramBuilder::rewritesLoops(Package::Target target, const LoopRewriter::Found& loops) noexcept {
    const bool embedded = target == Package::Target::Glsl300es || target == Package::Target::Glsl310es;
    return embedded ? loops.leaves : target == Package::Target::Hlsl5 && loops.continuesInSwitch;
}

} // namespace haylen::shaderc
