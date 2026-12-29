#include "SpirvGraph.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include <spirv-tools/libspirv.h>
#include <spirv.hpp>

#include "ControlFlow.hpp"

namespace haylen::shaderc {

// Hands every instruction of the words to the module, with the ids that the grammar of SPIR-V finds among its operands.
class SpirvGraph::Parser {
  public:
    Parser(SpirvGraph& target, std::span<const std::uint32_t> source) : graph(target), words(source) {}

    void parse() {
        const spv_context context = spvContextCreate(SPV_ENV_UNIVERSAL_1_3);
        const spv_result_t result = spvBinaryParse(context, this, words.data(), words.size(), nullptr, read, nullptr);
        spvContextDestroy(context);
        if (result != SPV_SUCCESS) {
            throw std::runtime_error("A stage that glslang compiled is no module of SPIR-V.");
        }
    }

  private:
    SpirvGraph& graph;
    std::span<const std::uint32_t> words;
    std::size_t position = kHeaderWords;

    static spv_result_t read(void* user, const spv_parsed_instruction_t* parsed) {
        auto& parser = *static_cast<Parser*>(user);
        std::vector<std::uint32_t>& ids = parser.graph.ids;
        Instruction instruction{.opcode = parsed->opcode, .type = parsed->type_id, .result = parsed->result_id, .words = parser.words.subspan(parser.position, parsed->num_words), .firstId = static_cast<std::uint32_t>(ids.size())};
        for (const spv_parsed_operand_t& operand : std::span(parsed->operands, parsed->num_operands)) {
            if (operand.type == SPV_OPERAND_TYPE_ID || operand.type == SPV_OPERAND_TYPE_SCOPE_ID || operand.type == SPV_OPERAND_TYPE_MEMORY_SEMANTICS_ID) {
                ids.push_back(instruction.words[operand.offset]);
            }
        }
        instruction.idCount = static_cast<std::uint32_t>(ids.size()) - instruction.firstId;
        parser.position += parsed->num_words;
        parser.graph.instructions.push_back(instruction);
        return SPV_SUCCESS;
    }
};

SpirvGraph::SpirvGraph(std::span<const std::uint32_t> words) {
    Parser(*this, words).parse();
    definitions.assign(words[kBoundWord], kNone);
    places.assign(words[kBoundWord], kNone);
    for (std::uint32_t index = 0; index < instructions.size(); ++index) {
        const Instruction& instruction = instructions[index];
        if (instruction.result != 0) {
            definitions[instruction.result] = index;
        }
        if (instruction.opcode == spv::OpDecorate) {
            decorations.emplace(std::pair(instruction.words[1], instruction.words[2]), instruction.words.size() > 3 ? instruction.words[3] : 0);
        } else if (instruction.opcode >= spv::OpTypeVoid && instruction.opcode <= spv::OpTypePointer) {
            addType(instruction);
        }
        addToFunction(index);
        addPointer(instructions[index]);
    }

    // An entry point comes before the functions, so its function is found once every one of them is known.
    const auto start = std::ranges::find(instructions, static_cast<std::uint32_t>(spv::OpEntryPoint), &Instruction::opcode);
    entry = places[start->words[2]];
    for (Block& block : blocks) {
        findSuccessors(block);
    }
    for (Function& function : functions) {
        findRunning(function);
        findControllers(function);
    }
}

const SpirvGraph::Type& SpirvGraph::getType(std::uint32_t type) const {
    return types.at(type);
}

std::uint32_t SpirvGraph::getTypeOf(std::uint32_t id) const noexcept {
    return definitions[id] == kNone ? 0 : instructions[definitions[id]].type;
}

std::uint32_t SpirvGraph::countLeaves(std::uint32_t id) const {
    const auto found = types.find(getTypeOf(id));
    return found == types.end() || found->second.opcode == spv::OpTypeVoid ? 0 : found->second.leaves;
}

std::uint32_t SpirvGraph::getStorage(std::uint32_t root) const {
    return getType(getTypeOf(root)).storage;
}

const SpirvGraph::Pointer* SpirvGraph::findPointer(std::uint32_t id) const noexcept {
    const auto found = pointers.find(id);
    return found == pointers.end() ? nullptr : &found->second;
}

std::uint32_t SpirvGraph::enter(std::uint32_t& type, std::uint32_t part) const {
    const Type& composite = getType(type);
    if (composite.opcode != spv::OpTypeStruct) {
        type = composite.parts[0];
        return composite.opcode == spv::OpTypeVector ? part : 0;
    }

    std::uint32_t first = 0;
    for (std::uint32_t member = 0; member < part; ++member) {
        first += getType(composite.parts[member]).leaves;
    }
    type = composite.parts[part];
    return first;
}

std::uint32_t SpirvGraph::findDecoration(std::uint32_t id, std::uint32_t decoration) const noexcept {
    const auto found = decorations.find({id, decoration});
    return found == decorations.end() ? kNone : found->second;
}

void SpirvGraph::addType(const Instruction& instruction) {
    Type type{.opcode = instruction.opcode};
    switch (instruction.opcode) {
    case spv::OpTypeStruct:
        type.parts.assign(instruction.words.begin() + 2, instruction.words.end());
        type.leaves = 0;
        for (const std::uint32_t part : type.parts) {
            type.leaves += getType(part).leaves;
        }
        break;
    case spv::OpTypeVector:
        type.parts = {instruction.words[2]};
        type.leaves = instruction.words[3];
        break;
    case spv::OpTypeMatrix:
    case spv::OpTypeArray:
    case spv::OpTypeRuntimeArray:
        type.parts = {instruction.words[2]};
        type.leaves = getType(instruction.words[2]).leaves;
        break;
    case spv::OpTypePointer:
        type.storage = instruction.words[2];
        type.parts = {instruction.words[3]};
        type.leaves = getType(instruction.words[3]).leaves;
        break;
    default:
        break;
    }
    types.emplace(instruction.result, std::move(type));
}

// A chain of indices goes from the place of its base into the parts that it names, and a texel of an image is the image itself.
void SpirvGraph::addPointer(const Instruction& instruction) {
    if (instruction.type == 0 || instruction.opcode == spv::OpFunction) {
        return;
    }

    if (instruction.opcode == spv::OpImageTexelPointer) {
        Pointer pointer = pointers.at(instruction.words[3]);
        pointer.indices.insert(pointer.indices.end(), {instruction.words[4], instruction.words[5]});
        pointers.emplace(instruction.result, std::move(pointer));
        return;
    }
    if (getType(instruction.type).opcode != spv::OpTypePointer) {
        return;
    }
    if (instruction.opcode != spv::OpAccessChain && instruction.opcode != spv::OpInBoundsAccessChain) {
        pointers.emplace(instruction.result, Pointer{.root = instruction.result, .count = getType(instruction.type).leaves});
        return;
    }

    const std::uint32_t base = instruction.words[3];
    Pointer pointer = pointers.at(base);
    std::uint32_t type = getType(getTypeOf(base)).parts[0];
    for (const std::uint32_t index : instruction.words.subspan(4)) {
        const Instruction& definition = instructions[definitions[index]];
        const bool constant = definition.opcode == spv::OpConstant;
        if (!constant) {
            pointer.indices.push_back(index);
        }
        if (getType(type).opcode == spv::OpTypeVector && !constant) {
            pointer.picked = true;
            type = getType(type).parts[0];
            continue;
        }
        pointer.first += enter(type, constant ? definition.words[3] : 0);
        pointer.count = getType(type).leaves;
    }
    pointers.emplace(instruction.result, std::move(pointer));
}

void SpirvGraph::addToFunction(std::uint32_t index) {
    Instruction& instruction = instructions[index];
    if (instruction.opcode == spv::OpLine || instruction.opcode == spv::OpNoLine) {
        return;
    }

    if (instruction.opcode == spv::OpFunction) {
        places[instruction.result] = static_cast<std::uint32_t>(functions.size());
        functions.push_back({.firstBlock = static_cast<std::uint32_t>(blocks.size())});
    } else if (instruction.opcode == spv::OpFunctionParameter) {
        places[instruction.result] = static_cast<std::uint32_t>(functions.size() - 1);
        functions.back().parameters.push_back(instruction.result);
    } else if (instruction.opcode == spv::OpLabel) {
        places[instruction.result] = static_cast<std::uint32_t>(blocks.size());
        blocks.push_back({.function = static_cast<std::uint32_t>(functions.size() - 1)});
        ++functions.back().blockCount;
    } else if (!functions.empty() && functions.back().blockCount > 0 && instruction.opcode != spv::OpFunctionEnd) {
        // The last instruction of a block ends it, and every instruction before it takes that place first.
        instruction.block = static_cast<std::uint32_t>(blocks.size() - 1);
        blocks.back().terminator = index;
        if (instruction.opcode == spv::OpReturnValue) {
            functions.back().returns.push_back(index);
        } else if (instruction.opcode == spv::OpFunctionCall) {
            functions.back().calls.push_back(index);
        }
    }
}

void SpirvGraph::findSuccessors(Block& block) const {
    const std::span<const std::uint32_t> words = instructions[block.terminator].words;
    switch (instructions[block.terminator].opcode) {
    case spv::OpBranch:
        block.successors = {places[words[1]]};
        break;
    case spv::OpBranchConditional: {
        const std::optional<bool> condition = evaluate(words[1]);
        if (condition != false) {
            block.successors.push_back(places[words[2]]);
        }
        if (condition != true) {
            block.successors.push_back(places[words[3]]);
        }
        break;
    }
    case spv::OpSwitch:
        // The default comes first, and a literal comes before the label of every other case.
        for (std::size_t word = 2; word < words.size(); word += 2) {
            block.successors.push_back(places[words[word]]);
        }
        break;
    default:
        break;
    }
}

// Marks the blocks that the first block of the function reaches, and lets go of the calls and the returns of the others.
void SpirvGraph::findRunning(Function& function) {
    std::vector<std::uint32_t> open = {function.firstBlock};
    blocks[function.firstBlock].runs = true;
    while (!open.empty()) {
        const std::uint32_t block = open.back();
        open.pop_back();
        for (const std::uint32_t successor : blocks[block].successors) {
            if (!blocks[successor].runs) {
                blocks[successor].runs = true;
                open.push_back(successor);
            }
        }
    }

    const auto skipped = [this](std::uint32_t index) { return !blocks[instructions[index].block].runs; };
    std::erase_if(function.calls, skipped);
    std::erase_if(function.returns, skipped);
}

void SpirvGraph::findControllers(const Function& function) {
    std::vector<std::vector<std::uint32_t>> ways(function.blockCount);
    for (std::uint32_t block = 0; block < function.blockCount; ++block) {
        for (const std::uint32_t successor : blocks[function.firstBlock + block].successors) {
            ways[block].push_back(successor - function.firstBlock);
        }
    }

    const std::vector<std::vector<std::uint32_t>> controllers = ControlFlow(std::move(ways)).findControllers();
    for (std::uint32_t block = 0; block < function.blockCount; ++block) {
        for (const std::uint32_t controller : controllers[block]) {
            blocks[function.firstBlock + block].controllers.push_back(function.firstBlock + controller);
        }
    }
}

// The value of a condition that the constants of the stage decide alone, such as a "@constant" of a target that takes the value of the variant.
std::optional<bool> SpirvGraph::evaluate(std::uint32_t condition) const {
    const Instruction& instruction = instructions[definitions[condition]];
    switch (instruction.opcode) {
    case spv::OpConstantTrue:
        return true;
    case spv::OpConstantFalse:
        return false;
    case spv::OpLogicalNot: {
        const std::optional<bool> value = evaluate(instruction.words[3]);
        return value ? std::optional<bool>(!*value) : std::nullopt;
    }
    case spv::OpLogicalAnd:
    case spv::OpLogicalOr: {
        // One operand decides a conjunction when it is false and a disjunction when it is true.
        const bool deciding = instruction.opcode == spv::OpLogicalOr;
        const std::optional<bool> left = evaluate(instruction.words[3]);
        const std::optional<bool> right = evaluate(instruction.words[4]);
        if (left == deciding || right == deciding) {
            return deciding;
        }
        return left && right ? std::optional<bool>(!deciding) : std::nullopt;
    }
    default:
        return std::nullopt;
    }
}

} // namespace haylen::shaderc
