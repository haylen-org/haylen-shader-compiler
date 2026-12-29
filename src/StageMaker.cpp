#include "StageMaker.hpp"

#include <algorithm>
#include <cstring>
#include <format>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

#include <spirv-tools/optimizer.hpp>

#include "ByteReader.hpp"
#include "ByteWriter.hpp"
#include "DeclarationCodec.hpp"
#include "Reflector.hpp"
#include "SpirvLines.hpp"
#include "SpirvPatcher.hpp"
#include "haylen/shaderc/CompileError.hpp"
#include "haylen/shaderc/PackageReader.hpp"
#include "haylen/shaderc/PackageWriter.hpp"

namespace haylen::shaderc {

StageMaker::StageMaker(const ShaderSource& compiled, bool writesSourceMap, const StageCache& stageCache) : source(compiled), text(compiled), sourceMap(writesSourceMap), cache(stageCache) {}

StageCode StageMaker::preprocess(const StageForm& form) const {
    return StageCompiler::preprocess(source, text, form);
}

// Only declarations without errors stay in the cache.
StageCompiler::Declared StageMaker::declare(const StageForm& form, const StageCode& code, const StageCompiler::Predict& predict, std::optional<std::pair<StageCompiler::Interface, Made>>& made) const {
    const StageCache::Bytes key = code.isWhole() ? describe(form, code) : StageCache::Bytes{};
    if (const std::optional<StageCache::Bytes> kept = code.isWhole() ? cache.find(StageCache::Step::Declarations, key) : std::nullopt) {
        ByteReader reader(*kept);
        StageCompiler::Declared declared{.parsed = true, .loops = {.leaves = reader.readByte() != 0, .continuesInSwitch = reader.readByte() != 0}, .kept = true};
        declared.declarations = DeclarationCodec::read(reader);
        return declared;
    }

    std::optional<std::pair<StageCompiler::Interface, StageCompiler::Compiled>> compiled;
    StageCompiler::Declared declared = StageCompiler::declare(source, text, form, sourceMap, predict, compiled);
    if (code.isWhole() && declared.parsed && declared.errors.empty()) {
        ByteWriter kept;
        kept.writeByte(declared.loops.leaves ? 1 : 0);
        kept.writeByte(declared.loops.continuesInSwitch ? 1 : 0);
        DeclarationCodec::write(kept, declared.declarations);
        cache.keep(StageCache::Step::Declarations, key, kept.getBytes());
    }
    if (compiled) {
        try {
            Made finished = finish(form, code, compiled->second);
            if (code.isWhole()) {
                cache.keep(StageCache::Step::Stage, describe(form, code, compiled->first), write(finished));
            }
            made = {std::move(compiled->first), std::move(finished)};
        } catch (const CompileError&) {
            // The stage reports its errors once the links of the programs hold none.
            made.reset();
        }
    }
    return declared;
}

StageCompiler::Declared StageMaker::declareAgain(const StageForm& form) const {
    std::optional<std::pair<StageCompiler::Interface, StageCompiler::Compiled>> compiled;
    return StageCompiler::declare(source, text, form, sourceMap, [](const StageCompiler::Declared&) { return std::nullopt; }, compiled);
}

StageMaker::Made StageMaker::make(const StageForm& form, const StageCode& code, const StageCompiler::Interface& assigned) const {
    const auto compile = [this, &form, &code, &assigned] { return finish(form, code, StageCompiler::compile(source, text, form, assigned, sourceMap)); };
    if (!code.isWhole()) {
        return compile();
    }

    const StageCache::Bytes key = describe(form, code, assigned);
    if (const std::optional<StageCache::Bytes> kept = cache.find(StageCache::Step::Stage, key)) {
        return read(*kept);
    }
    Made made = compile();
    cache.keep(StageCache::Step::Stage, key, write(made));
    return made;
}

// Everything besides its code that decides what a form declares: its kind, its requirements, which choose the version of SPIR-V, and the names of its stream frames.
StageCache::Bytes StageMaker::describe(const StageForm& form, const StageCode& code) const {
    const ShaderSource::Stage& stage = source.stages[form.stage];
    ByteWriter key;
    key.writeByte(static_cast<std::uint8_t>(stage.kind));
    key.writeWord(form.requirements);
    key.writeCount(stage.frames.size(), 4);
    for (const ShaderSource::Frame& frame : stage.frames) {
        key.writeString(frame.name);
    }
    const std::string whole = code.readText();
    key.writeBytes({reinterpret_cast<const std::uint8_t*>(whole.data()), whole.size()});
    return std::move(key.getBytes());
}

// A stage also depends on its interface, on whether it keeps lines, folds branches and rewrites loops, and on the tags and the frames that its reflection reads.
StageCache::Bytes StageMaker::describe(const StageForm& form, const StageCode& code, const StageCompiler::Interface& assigned) const {
    const ShaderSource::Stage& stage = source.stages[form.stage];
    ByteWriter key;
    key.writeByte(static_cast<std::uint8_t>((sourceMap ? 1U : 0U) | (form.rewritesLoops ? 2U : 0U) | (text.compilesValues(form) ? 4U : 0U)));
    for (const std::vector<int>* locations : {&assigned.inputs, &assigned.outputs}) {
        key.writeCount(locations->size(), 4);
        for (const int location : *locations) {
            key.writeWord(static_cast<std::uint32_t>(location));
        }
    }
    key.writeCount(stage.sampleTags.size(), 4);
    for (const ShaderSource::SampleTag& tag : stage.sampleTags) {
        key.writeString(tag.texture);
        key.writeByte(static_cast<std::uint8_t>(tag.type));
    }
    key.writeCount(stage.samplerTags.size(), 4);
    for (const ShaderSource::SamplerTag& tag : stage.samplerTags) {
        key.writeString(tag.sampler);
        key.writeByte(static_cast<std::uint8_t>(tag.type));
    }
    key.writeByte(static_cast<std::uint8_t>(form.frames));
    for (const ShaderSource::Frame& frame : stage.frames) {
        for (const int slot : {frame.texture, frame.chroma, frame.conversion}) {
            key.writeWord(static_cast<std::uint32_t>(slot));
        }
    }
    key.writeBytes(describe(form, code));
    return std::move(key.getBytes());
}

StageMaker::Made StageMaker::finish(const StageForm& form, const StageCode& code, const StageCompiler::Compiled& compiled) const {
    Made made{.words = trim(compiled.words, text.compilesValues(form))};
    checkInstructions(made.words, source.stages[form.stage]);
    made.reads = ReadFinder::find(made.words);
    made.layout = Reflector::reflect(compiled, made.words, form, source);
    if (sourceMap) {
        const std::vector<int> lines = code.readLines();
        SpirvLines::renumber(made.words, [&lines](int line) { return StageCode::numberOf(lines, line); });
    }
    return made;
}

// Metal hands a stage no length of a buffer, so the length of the array without a size that ends a storage buffer is no part of the language, WebGPU has no atomic functions on storage images, which SPIR-V reaches through a pointer to a texel, and Metal hands a stage only its own sample of an attachment. Each one is reported once.
void StageMaker::checkInstructions(const std::vector<std::uint32_t>& words, const ShaderSource::Stage& stage) const {
    bool length = false;
    bool atomic = false;
    bool sample = false;
    std::set<std::uint32_t> ownSamples;
    std::size_t position = kHeaderWords;
    while (position < words.size()) {
        const std::uint32_t count = words[position] >> 16;
        const std::uint32_t opcode = words[position] & 0xffffU;
        length = length || opcode == kArrayLengthOpcode;
        atomic = atomic || opcode == kImageTexelPointerOpcode;

        // The ids of the built-in variable of the sample and of the values loaded from it, which the module gives before their uses. The language has no other read of the samples of an image than the one of a tile input.
        if (opcode == kDecorateOpcode && count == 4 && words[position + 2] == kBuiltInDecoration && words[position + 3] == kSampleIdBuiltIn) {
            ownSamples.insert(words[position + 1]);
        } else if (opcode == kLoadOpcode && ownSamples.contains(words[position + 3])) {
            ownSamples.insert(words[position + 2]);
        } else if (opcode == kImageReadOpcode && count > 6 && (words[position + 5] & kSampleOperand) != 0) {
            sample = sample || !ownSamples.contains(words[position + 6]);
        }
        position += std::max<std::uint32_t>(count, 1);
    }

    std::vector<Diagnostic> diagnostics;
    const std::string_view kind = Package::stageName(stage.kind);
    if (length) {
        diagnostics.push_back(source.diagnose(stage.location, std::format("The {} stage \"{}\" reads the length of the array of a storage buffer, which Metal cannot hand a stage. Pass the number of its elements in the buffer or in a uniform block.", kind, stage.name)));
    }
    if (atomic) {
        diagnostics.push_back(source.diagnose(stage.location, std::format("The {} stage \"{}\" runs an atomic function on a storage image, which WebGPU has none of. Keep the values in a storage buffer and change them with the atomic functions of storage buffers.", kind, stage.name)));
    }
    if (sample) {
        diagnostics.push_back(source.diagnose(stage.location, std::format("The {} stage \"{}\" reads a tile input at another sample than its own, which Metal cannot hand a stage. Read it with \"subpassLoad\" and \"gl_SampleID\" itself, such as \"subpassLoad(light, gl_SampleID)\".", kind, stage.name)));
    }
    if (!diagnostics.empty()) {
        throw CompileError(std::move(diagnostics));
    }
}

// The branch that the value of a constant rules out goes, with the condition itself, so the code is the one that a define would give. A value that the stage never reads, such as one that only some variants read or a vertex output that the fragment stage leaves out, would reach every target as a variable without a reader, which the compilers of the graphics APIs warn about, and so would a global variable that the stage only writes and the arguments of a call that changes nothing and whose result nothing reads. Each one that leaves can leave other values without a reader, so the stage loses them until nothing leaves. The interface of the stage stays whole, since Direct3D links the stages by it.
std::vector<std::uint32_t> StageMaker::trim(const std::vector<std::uint32_t>& words, bool foldsBranches) {
    std::vector<std::uint32_t> trimmed = eliminateDeadCode(words, foldsBranches);
    std::vector<std::uint32_t> read = SpirvPatcher::removeUnreadCalls(SpirvPatcher::removeUnreadVariables(trimmed));
    while (read.size() != trimmed.size()) {
        trimmed = eliminateDeadCode(read, false);
        read = SpirvPatcher::removeUnreadCalls(SpirvPatcher::removeUnreadVariables(trimmed));
    }
    return trimmed;
}

std::vector<std::uint32_t> StageMaker::eliminateDeadCode(const std::vector<std::uint32_t>& words, bool foldsBranches) {
    spvtools::Optimizer optimizer(StageCompiler::getEnvironment(words));
    if (foldsBranches) {
        optimizer.RegisterPass(spvtools::CreateDeadBranchElimPass());
    }
    optimizer.RegisterPass(spvtools::CreateAggressiveDCEPass(true));
    std::vector<std::uint32_t> trimmed;
    if (!optimizer.Run(words.data(), words.size(), &trimmed)) {
        throw std::runtime_error("The optimizer of SPIR-V refused a stage that glslang compiled.");
    }
    return trimmed;
}

// The reads of the stage come first, each buffer with its members, then its reflection, and its code takes the rest.
StageCache::Bytes StageMaker::write(const Made& made) {
    ByteWriter writer;
    writer.writeCount(made.reads.members.size(), 4);
    for (const auto& [buffer, members] : made.reads.members) {
        writer.writeByte(buffer.first ? 1 : 0);
        writer.writeCount(static_cast<std::size_t>(buffer.second), 4);
        writer.writeCount(members.size(), 4);
        for (const std::uint32_t member : members) {
            writer.writeWord(member);
        }
    }
    writer.writeBytes(PackageWriter::describeLayout(made.layout));
    writer.writeBytes({reinterpret_cast<const std::uint8_t*>(made.words.data()), made.words.size() * sizeof(std::uint32_t)});
    return std::move(writer.getBytes());
}

StageMaker::Made StageMaker::read(const StageCache::Bytes& bytes) {
    Made made;
    ByteReader reader(bytes);
    for (std::uint32_t buffer = reader.readWord(); buffer > 0; --buffer) {
        const bool storage = reader.readByte() != 0;
        const auto binding = static_cast<int>(reader.readWord());
        std::set<std::uint32_t>& members = made.reads.members[{storage, binding}];
        for (std::uint32_t member = reader.readWord(); member > 0; --member) {
            members.insert(reader.readWord());
        }
    }
    made.layout = PackageReader::readLayout(reader);
    const std::span<const std::uint8_t> words = reader.readRest();
    made.words.resize(words.size() / sizeof(std::uint32_t));
    std::memcpy(made.words.data(), words.data(), words.size());
    return made;
}

} // namespace haylen::shaderc
