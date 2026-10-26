#include "ReadFinder.hpp"

#include <algorithm>
#include <utility>

#include <GLSL.std.450.h>
#include <spirv.hpp>

#include "SpirvPatcher.hpp"

namespace haylen::shaderc {

ReadFinder::Reads ReadFinder::find(std::span<const std::uint32_t> words) {
    ReadFinder finder(words);
    finder.walk();
    return std::move(finder.reads);
}

ReadFinder::Locations ReadFinder::findInputs(std::span<const std::uint32_t> words, const Locations* used) {
    ReadFinder finder(words);
    finder.usedOutputs = used;
    finder.walk();
    return std::move(finder.inputs);
}

ReadFinder::ReadFinder(std::span<const std::uint32_t> words) : graph(words) {}

void ReadFinder::walk() {
    numberSteps();
    findRunning();
    collect();
    findWrites();
    needEffects();
    while (!open.empty()) {
        const Step step = open.back();
        open.pop_back();
        follow(step);
    }
}

// Every step takes one number, which tells whether the walk reached it: one for each component of an id and one for each block, call and function.
void ReadFinder::numberSteps() {
    std::size_t count = 0;
    const auto number = [this, &count](Kind kind, std::size_t size, const auto& countOf) {
        std::vector<std::size_t>& first = firsts[static_cast<std::size_t>(kind)];
        first.reserve(size);
        for (std::uint32_t id = 0; id < size; ++id) {
            first.push_back(count);
            count += countOf(id);
        }
    };
    const auto countLeaves = [this](std::uint32_t id) { return graph.countLeaves(id); };
    const auto countOne = [](std::uint32_t) { return std::size_t{1}; };
    number(Kind::Value, graph.getBound(), countLeaves);
    number(Kind::Memory, graph.getBound(), countLeaves);
    number(Kind::Written, graph.getBound(), countLeaves);
    number(Kind::Block, graph.getBlocks().size(), countOne);
    number(Kind::Call, graph.getInstructions().size(), countOne);
    number(Kind::Function, graph.getFunctions().size(), countOne);
    needed.assign(count, false);
}

// Finds the functions that the entry point calls, itself or through others.
void ReadFinder::findRunning() {
    runs.assign(graph.getFunctions().size(), false);
    runs[graph.getEntry()] = true;
    std::vector<std::uint32_t> found = {graph.getEntry()};
    while (!found.empty()) {
        const SpirvGraph::Function& function = graph.getFunctions()[found.back()];
        found.pop_back();
        for (const std::uint32_t call : function.calls) {
            const std::uint32_t callee = graph.getFunction(graph.getInstructions()[call].words[3]);
            if (!runs[callee]) {
                runs[callee] = true;
                found.push_back(callee);
            }
        }
    }
}

// Lists the calls of each function, and the stores and the calls that take a pointer into each variable and each pointer parameter.
void ReadFinder::collect() {
    calls.resize(graph.getFunctions().size());
    const std::vector<SpirvGraph::Instruction>& instructions = graph.getInstructions();
    for (std::uint32_t index = 0; index < instructions.size(); ++index) {
        const SpirvGraph::Instruction& instruction = instructions[index];
        if (!isRunning(instruction)) {
            continue;
        }

        if (instruction.opcode == spv::OpStore) {
            stores[graph.findPointer(instruction.words[1])->root].push_back(index);
        } else if (instruction.opcode == spv::OpFunctionCall) {
            const std::uint32_t callee = graph.getFunction(instruction.words[3]);
            calls[callee].push_back(index);
            const std::vector<std::uint32_t>& parameters = graph.getFunctions()[callee].parameters;
            for (std::size_t place = 0; place < parameters.size(); ++place) {
                const SpirvGraph::Pointer* pointer = graph.findPointer(instruction.words[4 + place]);
                if (pointer != nullptr) {
                    passes[pointer->root].push_back({.call = index, .parameter = parameters[place], .pointer = pointer});
                }
            }
        }
    }
}

// Finds the components that each function writes through its pointer parameters, itself or through the functions that it hands them to, until no call adds one.
void ReadFinder::findWrites() {
    for (const auto& [root, passed] : passes) {
        for (const Pass& pass : passed) {
            writes.try_emplace(pass.parameter, graph.countLeaves(pass.parameter), false);
        }
    }

    bool changed = true;
    const auto write = [&changed](std::vector<bool>& written, std::uint32_t leaf) {
        changed = changed || !written[leaf];
        written[leaf] = true;
    };
    while (changed) {
        changed = false;
        for (auto& [parameter, written] : writes) {
            for (const std::uint32_t store : stores[parameter]) {
                const SpirvGraph::Pointer& pointer = *graph.findPointer(graph.getInstructions()[store].words[1]);
                for (std::uint32_t leaf = pointer.first; leaf < pointer.first + pointer.count; ++leaf) {
                    write(written, leaf);
                }
            }
            for (const Pass& pass : passes[parameter]) {
                const std::vector<bool>& handed = writes.at(pass.parameter);
                for (std::uint32_t leaf = pass.pointer->first; leaf < pass.pointer->first + pass.pointer->count; ++leaf) {
                    if (handed[pass.pointer->toValue(leaf)]) {
                        write(written, leaf);
                    }
                }
            }
        }
    }
}

// The walk starts at what leaves the stage: the stores into its outputs and its buffers and the instructions that change more than a value, each of which runs only where the calls of its function run.
void ReadFinder::needEffects() {
    for (const auto& [root, stored] : stores) {
        if (isPrivate(root) || isParameter(root)) {
            continue;
        }
        for (const std::uint32_t store : stored) {
            const SpirvGraph::Pointer& pointer = *graph.findPointer(graph.getInstructions()[store].words[1]);
            for (std::uint32_t leaf = pointer.first; leaf < pointer.first + pointer.count; ++leaf) {
                if (isEffect(root, leaf)) {
                    needStore(store, leaf);
                    addRead(root, leaf);
                }
            }
        }
    }
    for (const auto& [root, passed] : passes) {
        if (isPrivate(root) || isParameter(root)) {
            continue;
        }
        for (const Pass& pass : passed) {
            for (std::uint32_t leaf = pass.pointer->first; leaf < pass.pointer->first + pass.pointer->count; ++leaf) {
                if (isEffect(root, leaf)) {
                    needWritten(pass, root, leaf);
                }
            }
        }
    }
    for (const SpirvGraph::Instruction& instruction : graph.getInstructions()) {
        if (isRunning(instruction) && SpirvPatcher::changesOtherInvocations(instruction.opcode)) {
            needOperands(instruction);
            need(Kind::Block, instruction.block);
            need(Kind::Function, graph.getBlocks()[instruction.block].function);
        }
    }
}

void ReadFinder::need(Kind kind, std::uint32_t id, std::uint32_t leaf) {
    const std::size_t number = firsts[static_cast<std::size_t>(kind)][id] + leaf;
    if (!needed[number]) {
        needed[number] = true;
        open.push_back({.kind = kind, .id = id, .leaf = leaf});
    }
}

bool ReadFinder::isNeeded(Kind kind, std::uint32_t id, std::uint32_t leaf) const {
    return needed[firsts[static_cast<std::size_t>(kind)][id] + leaf];
}

void ReadFinder::needWhole(std::uint32_t id) {
    const SpirvGraph::Pointer* pointer = graph.findPointer(id);
    const std::uint32_t count = graph.countLeaves(id);
    for (std::uint32_t leaf = 0; leaf < count; ++leaf) {
        if (pointer == nullptr) {
            need(Kind::Value, id, leaf);
        } else {
            needPointer(*pointer, leaf);
        }
    }
}

void ReadFinder::needOperands(const SpirvGraph::Instruction& instruction) {
    for (const std::uint32_t id : graph.getIds(instruction)) {
        needWhole(id);
    }
}

// Needs a component of the value behind a pointer, with the indices that choose where the pointer points.
void ReadFinder::needPointer(const SpirvGraph::Pointer& pointer, std::uint32_t leaf) {
    for (std::uint32_t place = pointer.first; place < pointer.first + pointer.count; ++place) {
        if (pointer.toValue(place) == leaf) {
            need(Kind::Memory, pointer.root, place);
        }
    }
    for (const std::uint32_t index : pointer.indices) {
        needWhole(index);
    }
}

// Needs what a store writes into a component of its variable, where it writes it and the branches that let it run. A store into a variable of the whole stage reaches the functions that run after its own, so every call of its function counts.
void ReadFinder::needStore(std::uint32_t store, std::uint32_t leaf) {
    const SpirvGraph::Instruction& instruction = graph.getInstructions()[store];
    const SpirvGraph::Pointer& pointer = *graph.findPointer(instruction.words[1]);
    if (!pointer.holds(leaf)) {
        return;
    }

    need(Kind::Value, instruction.words[2], pointer.toValue(leaf));
    for (const std::uint32_t index : pointer.indices) {
        needWhole(index);
    }
    need(Kind::Block, instruction.block);
    if (!isParameter(pointer.root) && graph.getStorage(pointer.root) != spv::StorageClassFunction) {
        need(Kind::Function, graph.getBlocks()[instruction.block].function);
    }
}

// Needs the call that writes a component of a variable through a pointer, when the function that it calls writes it.
void ReadFinder::needWritten(const Pass& pass, std::uint32_t root, std::uint32_t leaf) {
    if (!pass.pointer->holds(leaf) || !writes.at(pass.parameter)[pass.pointer->toValue(leaf)]) {
        return;
    }

    need(Kind::Written, pass.parameter, pass.pointer->toValue(leaf));
    need(Kind::Call, pass.call);
    for (const std::uint32_t index : pass.pointer->indices) {
        needWhole(index);
    }
    if (!isParameter(root) && graph.getStorage(root) != spv::StorageClassFunction) {
        need(Kind::Function, graph.getBlocks()[graph.getInstructions()[pass.call].block].function);
    }
}

void ReadFinder::follow(const Step& step) {
    switch (step.kind) {
    case Kind::Value:
        followValue(step.id, step.leaf);
        break;
    case Kind::Memory:
        followMemory(step.id, step.leaf);
        break;
    case Kind::Written:
        followStores(step.id, step.leaf);
        break;
    case Kind::Block:
        for (const std::uint32_t controller : graph.getBlocks()[step.id].controllers) {
            needWhole(graph.getInstructions()[graph.getBlocks()[controller].terminator].words[1]);
            need(Kind::Block, controller);
        }
        break;
    case Kind::Call:
        followCall(step.id);
        break;
    case Kind::Function:
        for (const std::uint32_t call : calls[step.id]) {
            need(Kind::Call, call);
            need(Kind::Function, graph.getBlocks()[graph.getInstructions()[call].block].function);
        }
        break;
    }
}

// Goes from a component of a value to the values that make it, one component of each where the instruction moves or computes its components one by one.
void ReadFinder::followValue(std::uint32_t id, std::uint32_t leaf) {
    const SpirvGraph::Instruction& instruction = graph.getInstructions()[graph.getDefinition(id)];
    if (instruction.opcode == spv::OpFunctionParameter) {
        followParameter(id, leaf);
        return;
    }
    if (instruction.block == SpirvGraph::kNone) {
        return;
    }

    switch (instruction.opcode) {
    case spv::OpLoad:
        needPointer(*graph.findPointer(instruction.words[3]), leaf);
        break;
    case spv::OpFunctionCall: {
        const std::uint32_t index = graph.getDefinition(id);
        const SpirvGraph::Function& function = graph.getFunctions()[graph.getFunction(instruction.words[3])];
        need(Kind::Call, index);
        for (const std::uint32_t result : function.returns) {
            need(Kind::Value, graph.getInstructions()[result].words[1], leaf);
            need(Kind::Block, graph.getInstructions()[result].block);
        }
        break;
    }
    case spv::OpPhi:
        for (std::size_t word = 3; word < instruction.words.size(); word += 2) {
            const std::uint32_t from = graph.getBlock(instruction.words[word + 1]);
            if (graph.getBlocks()[from].runs) {
                need(Kind::Value, instruction.words[word], leaf);
                need(Kind::Block, from);
            }
        }
        break;
    case spv::OpCompositeExtract:
    case spv::OpCompositeInsert:
    case spv::OpCompositeConstruct:
    case spv::OpVectorShuffle:
    case spv::OpCopyObject:
        followComposite(instruction, leaf);
        break;
    default:
        for (const std::uint32_t operand : graph.getIds(instruction)) {
            const bool matches = graph.findPointer(operand) == nullptr && graph.countLeaves(operand) == graph.countLeaves(id);
            if (matches && keepsComponents(instruction)) {
                need(Kind::Value, operand, leaf);
            } else {
                needWhole(operand);
            }
        }
        break;
    }
}

void ReadFinder::followComposite(const SpirvGraph::Instruction& instruction, std::uint32_t leaf) {
    const std::span<const std::uint32_t> words = instruction.words;
    if (instruction.opcode == spv::OpCopyObject) {
        need(Kind::Value, words[3], leaf);
    } else if (instruction.opcode == spv::OpCompositeExtract) {
        std::uint32_t type = graph.getTypeOf(words[3]);
        std::uint32_t first = 0;
        for (const std::uint32_t part : words.subspan(4)) {
            first += graph.enter(type, part);
        }
        need(Kind::Value, words[3], first + leaf);
    } else if (instruction.opcode == spv::OpCompositeInsert) {
        // An element of an array or a column of a matrix shares its components with the others, which the composite keeps.
        std::uint32_t type = instruction.type;
        std::uint32_t first = 0;
        bool shared = false;
        for (const std::uint32_t part : words.subspan(5)) {
            const std::uint32_t opcode = graph.getType(type).opcode;
            shared = shared || (opcode != spv::OpTypeStruct && opcode != spv::OpTypeVector);
            first += graph.enter(type, part);
        }
        const bool inserted = leaf >= first && leaf - first < graph.getType(type).leaves;
        if (inserted) {
            need(Kind::Value, words[3], leaf - first);
        }
        if (!inserted || shared) {
            need(Kind::Value, words[4], leaf);
        }
    } else if (instruction.opcode == spv::OpVectorShuffle) {
        const std::uint32_t component = words[5 + leaf];
        const std::uint32_t count = graph.countLeaves(words[3]);
        if (component != SpirvGraph::kNone) {
            need(Kind::Value, component < count ? words[3] : words[4], component < count ? component : component - count);
        }
    } else {
        // A structure and a vector hold the components of their parts one after the other, and an array and a matrix hold those of every part in the same places.
        const std::uint32_t opcode = graph.getType(instruction.type).opcode;
        const bool shared = opcode != spv::OpTypeStruct && opcode != spv::OpTypeVector;
        std::uint32_t first = 0;
        for (const std::uint32_t part : words.subspan(3)) {
            const std::uint32_t count = graph.countLeaves(part);
            if (leaf >= first && leaf - first < count) {
                need(Kind::Value, part, leaf - first);
            }
            first += shared ? 0 : count;
        }
    }
}

// Goes from a component of a variable to every store that writes it, or to the calls that hand a pointer parameter what it points to, while a uniform block or a storage buffer notes its member.
void ReadFinder::followMemory(std::uint32_t root, std::uint32_t leaf) {
    if (isParameter(root)) {
        followParameter(root, leaf);
        if (writes.at(root)[leaf]) {
            need(Kind::Written, root, leaf);
        }
    } else if (isPrivate(root)) {
        followStores(root, leaf);
    } else {
        addRead(root, leaf);
    }
}

void ReadFinder::followStores(std::uint32_t root, std::uint32_t leaf) {
    for (const std::uint32_t store : stores[root]) {
        needStore(store, leaf);
    }
    for (const Pass& pass : passes[root]) {
        needWritten(pass, root, leaf);
    }
}

// A parameter takes its value from every call that the walk reached, and from the others as the walk reaches them.
void ReadFinder::followParameter(std::uint32_t parameter, std::uint32_t leaf) {
    const std::uint32_t function = graph.getFunction(parameter);
    for (const std::uint32_t call : calls[function]) {
        if (isNeeded(Kind::Call, call)) {
            needArgument(call, parameter, leaf);
        }
    }
}

void ReadFinder::followCall(std::uint32_t call) {
    const SpirvGraph::Instruction& instruction = graph.getInstructions()[call];
    need(Kind::Block, instruction.block);
    for (const std::uint32_t parameter : graph.getFunctions()[graph.getFunction(instruction.words[3])].parameters) {
        const Kind kind = graph.findPointer(parameter) == nullptr ? Kind::Value : Kind::Memory;
        for (std::uint32_t leaf = 0; leaf < graph.countLeaves(parameter); ++leaf) {
            if (isNeeded(kind, parameter, leaf)) {
                needArgument(call, parameter, leaf);
            }
        }
    }
}

void ReadFinder::needArgument(std::uint32_t call, std::uint32_t parameter, std::uint32_t leaf) {
    const SpirvGraph::Instruction& instruction = graph.getInstructions()[call];
    const std::vector<std::uint32_t>& parameters = graph.getFunctions()[graph.getFunction(instruction.words[3])].parameters;
    const auto place = static_cast<std::size_t>(std::ranges::find(parameters, parameter) - parameters.begin());
    const std::uint32_t argument = instruction.words[4 + place];
    const SpirvGraph::Pointer* pointer = graph.findPointer(argument);
    if (pointer == nullptr) {
        need(Kind::Value, argument, leaf);
    } else {
        needPointer(*pointer, leaf);
    }
}

// A block of an array of blocks shares its members with the others, and an input without a location is one that the graphics API gives.
void ReadFinder::addRead(std::uint32_t root, std::uint32_t leaf) {
    const std::uint32_t storage = graph.getStorage(root);
    if (storage == spv::StorageClassInput) {
        const std::uint32_t location = graph.findDecoration(root, spv::DecorationLocation);
        if (location != SpirvGraph::kNone) {
            inputs[static_cast<int>(location)].insert(leaf);
        }
        return;
    }
    if (storage != spv::StorageClassUniform && storage != spv::StorageClassStorageBuffer) {
        return;
    }

    std::uint32_t type = graph.getType(graph.getTypeOf(root)).parts[0];
    while (graph.getType(type).opcode != spv::OpTypeStruct) {
        type = graph.getType(type).parts[0];
    }
    const std::vector<std::uint32_t>& members = graph.getType(type).parts;
    std::uint32_t member = 0;
    std::uint32_t end = graph.getType(members[0]).leaves;
    while (leaf >= end) {
        ++member;
        end += graph.getType(members[member]).leaves;
    }
    const bool buffer = storage == spv::StorageClassStorageBuffer || graph.findDecoration(type, spv::DecorationBufferBlock) != SpirvGraph::kNone;
    reads.members[{buffer, static_cast<int>(graph.findDecoration(root, spv::DecorationBinding))}].insert(member);
}

// Whether a write into a variable that leaves the stage counts, which a write into an output that the next stage never uses does not.
bool ReadFinder::isEffect(std::uint32_t root, std::uint32_t leaf) const {
    if (usedOutputs == nullptr || graph.getStorage(root) != spv::StorageClassOutput) {
        return true;
    }
    const std::uint32_t location = graph.findDecoration(root, spv::DecorationLocation);
    if (location == SpirvGraph::kNone) {
        return true;
    }
    const auto used = usedOutputs->find(static_cast<int>(location));
    return used != usedOutputs->end() && used->second.contains(leaf);
}

bool ReadFinder::isRunning(const SpirvGraph::Instruction& instruction) const {
    if (instruction.block == SpirvGraph::kNone) {
        return false;
    }
    const SpirvGraph::Block& block = graph.getBlocks()[instruction.block];
    return block.runs && runs[block.function];
}

bool ReadFinder::isPrivate(std::uint32_t root) const {
    const std::uint32_t storage = graph.getStorage(root);
    return !isParameter(root) && (storage == spv::StorageClassFunction || storage == spv::StorageClassPrivate);
}

bool ReadFinder::isParameter(std::uint32_t root) const {
    return graph.getInstructions()[graph.getDefinition(root)].opcode == spv::OpFunctionParameter;
}

// Whether each component of the result comes from the same component of each operand of as many components.
bool ReadFinder::keepsComponents(const SpirvGraph::Instruction& instruction) noexcept {
    const std::uint32_t opcode = instruction.opcode;
    if (opcode == spv::OpExtInst) {
        const std::uint32_t function = instruction.words[4];
        return function < GLSLstd450Determinant || (function >= GLSLstd450FMin && function <= GLSLstd450Fma) || function == GLSLstd450Ldexp || (function >= GLSLstd450FindILsb && function <= GLSLstd450FindUMsb) || (function >= GLSLstd450NMin && function <= GLSLstd450NClamp);
    }
    return (opcode >= spv::OpConvertFToU && opcode <= spv::OpQuantizeToF16) || (opcode >= spv::OpSNegate && opcode <= spv::OpMatrixTimesScalar) || (opcode >= spv::OpIsNan && opcode <= spv::OpFUnordGreaterThanEqual) || (opcode >= spv::OpShiftRightLogical && opcode <= spv::OpBitCount) || (opcode >= spv::OpDPdx && opcode <= spv::OpFwidthCoarse);
}

} // namespace haylen::shaderc
