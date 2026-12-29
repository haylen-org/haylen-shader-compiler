#include "SpirvPatcher.hpp"

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>

#include <GLSL.std.450.h>
#include <spirv.hpp>

namespace haylen::shaderc {

std::vector<std::uint32_t> SpirvPatcher::rebind(std::vector<std::uint32_t> words, const std::map<std::uint32_t, Binding>& bindings) {
    // Every instruction starts with its word count in the high half of its first word.
    std::size_t position = kHeaderWords;
    while (position < words.size()) {
        const std::uint32_t count = words[position] >> 16;
        const std::uint32_t opcode = words[position] & 0xFFFF;
        if (opcode == spv::OpDecorate && count >= 4) {
            const auto found = bindings.find(words[position + 1]);
            const std::uint32_t decoration = words[position + 2];
            if (found != bindings.end() && decoration == spv::DecorationDescriptorSet) {
                words[position + 3] = found->second.set;
            } else if (found != bindings.end() && decoration == spv::DecorationBinding) {
                words[position + 3] = found->second.binding;
            }
        }
        position += count;
    }
    return words;
}

std::vector<std::uint32_t> SpirvPatcher::refineDerivatives(std::vector<std::uint32_t> words) {
    bool capable = false;
    bool refined = false;
    for (std::size_t position = kHeaderWords; position < words.size(); position += words[position] >> 16) {
        const std::uint32_t count = words[position] >> 16;
        const std::uint32_t opcode = words[position] & 0xFFFF;
        capable = capable || (opcode == spv::OpCapability && words[position + 1] == spv::CapabilityDerivativeControl);
        if (opcode == spv::OpDPdx || opcode == spv::OpDPdy || opcode == spv::OpFwidth) {
            const std::uint32_t fine = opcode == spv::OpDPdx ? spv::OpDPdxFine : opcode == spv::OpDPdy ? spv::OpDPdyFine : spv::OpFwidthFine;
            words[position] = count << 16 | fine;
            refined = true;
        }
    }

    // The fine instructions need their capability, which goes first since capabilities open a module.
    if (refined && !capable) {
        const std::array<std::uint32_t, 2> capability = {2U << 16 | spv::OpCapability, spv::CapabilityDerivativeControl};
        words.insert(words.begin() + static_cast<std::ptrdiff_t>(kHeaderWords), capability.begin(), capability.end());
    }
    return words;
}

std::vector<std::uint32_t> SpirvPatcher::expandFineWidths(const std::vector<std::uint32_t>& words) {
    // The import of the instructions of GLSL, which glslang writes into every module, gives the absolute values.
    std::uint32_t glsl = 0;
    bool widths = false;
    for (std::size_t position = kHeaderWords; position < words.size(); position += words[position] >> 16) {
        const std::uint32_t count = words[position] >> 16;
        const std::uint32_t opcode = words[position] & 0xFFFF;
        if (opcode == spv::OpExtInstImport && readLiteral(words, position + 2, count - 2) == "GLSL.std.450") {
            glsl = words[position + 1];
        }
        widths = widths || opcode == spv::OpFwidthFine;
    }
    if (!widths) {
        return words;
    }

    // Every fine fwidth becomes the sum of the absolute fine derivatives, in ids past the bound of the module.
    std::vector<std::uint32_t> expanded(words.begin(), words.begin() + static_cast<std::ptrdiff_t>(kHeaderWords));
    expanded.reserve(words.size() + words.size() / 4);
    std::uint32_t bound = words[kBoundWord];
    for (std::size_t position = kHeaderWords; position < words.size(); position += words[position] >> 16) {
        const std::uint32_t count = words[position] >> 16;
        if ((words[position] & 0xFFFF) == spv::OpFwidthFine) {
            const std::uint32_t type = words[position + 1];
            const std::uint32_t value = words[position + 3];
            const std::uint32_t across = bound++;
            const std::uint32_t down = bound++;
            const std::uint32_t acrossSize = bound++;
            const std::uint32_t downSize = bound++;
            append(expanded, spv::OpDPdxFine, {type, across, value});
            append(expanded, spv::OpDPdyFine, {type, down, value});
            append(expanded, spv::OpExtInst, {type, acrossSize, glsl, GLSLstd450FAbs, across});
            append(expanded, spv::OpExtInst, {type, downSize, glsl, GLSLstd450FAbs, down});
            append(expanded, spv::OpFAdd, {type, words[position + 2], acrossSize, downSize});
        } else {
            expanded.insert(expanded.end(), words.begin() + static_cast<std::ptrdiff_t>(position), words.begin() + static_cast<std::ptrdiff_t>(position + count));
        }
    }
    expanded[kBoundWord] = bound;
    return expanded;
}

std::vector<std::uint32_t> SpirvPatcher::fetchMultisampledImages(const std::vector<std::uint32_t>& words) {
    // The types of multisampled images, the types of the sampled images made of them and the sampled images of those types with the image each one holds.
    std::set<std::uint32_t> imageTypes;
    std::set<std::uint32_t> sampledTypes;
    std::map<std::uint32_t, std::uint32_t> sampledImages;
    for (std::size_t position = kHeaderWords; position < words.size(); position += words[position] >> 16) {
        const std::uint32_t opcode = words[position] & 0xFFFF;
        if (opcode == spv::OpTypeImage && words[position + 6] == 1) {
            imageTypes.insert(words[position + 1]);
        } else if (opcode == spv::OpTypeSampledImage && imageTypes.contains(words[position + 2])) {
            sampledTypes.insert(words[position + 1]);
        } else if (opcode == spv::OpSampledImage && sampledTypes.contains(words[position + 1])) {
            sampledImages.emplace(words[position + 2], words[position + 3]);
        }
    }
    if (sampledImages.empty()) {
        return words;
    }

    // The image that a stage takes back out of such a sampled image becomes a copy of the image it holds, and the sampled images and their types go.
    std::vector<std::uint32_t> fetched(words.begin(), words.begin() + static_cast<std::ptrdiff_t>(kHeaderWords));
    fetched.reserve(words.size());
    for (std::size_t position = kHeaderWords; position < words.size(); position += words[position] >> 16) {
        const std::uint32_t count = words[position] >> 16;
        const std::uint32_t opcode = words[position] & 0xFFFF;
        const bool sampledType = opcode == spv::OpTypeSampledImage && sampledTypes.contains(words[position + 1]);
        const bool sampledImage = opcode == spv::OpSampledImage && sampledImages.contains(words[position + 2]);
        if (sampledType || sampledImage) {
            continue;
        }

        const auto held = opcode == spv::OpImage ? sampledImages.find(words[position + 3]) : sampledImages.end();
        if (held != sampledImages.end()) {
            append(fetched, spv::OpCopyObject, {words[position + 1], words[position + 2], held->second});
            continue;
        }

        fetched.insert(fetched.end(), words.begin() + static_cast<std::ptrdiff_t>(position), words.begin() + static_cast<std::ptrdiff_t>(position + count));
    }
    return fetched;
}

std::vector<std::uint32_t> SpirvPatcher::markDepthImages(const std::vector<std::uint32_t>& words, const std::vector<Binding>& depthBindings) {
    // The bindings that decorations give variables, the positions of the type declarations, the pointer types with what they point to, the types of variables and the sampled image type of each image type.
    std::map<std::uint32_t, Binding> bindings;
    std::map<std::uint32_t, std::size_t> imageTypes;
    std::map<std::uint32_t, std::pair<std::uint32_t, std::uint32_t>> pointers;
    std::map<std::uint32_t, std::size_t> positions;
    std::map<std::uint32_t, std::uint32_t> variables;
    std::map<std::uint32_t, std::uint32_t> sampledTypes;
    for (std::size_t position = kHeaderWords; position < words.size(); position += words[position] >> 16) {
        const std::uint32_t opcode = words[position] & 0xFFFF;
        if (opcode == spv::OpDecorate && words[position + 2] == spv::DecorationDescriptorSet) {
            bindings[words[position + 1]].set = words[position + 3];
        } else if (opcode == spv::OpDecorate && words[position + 2] == spv::DecorationBinding) {
            bindings[words[position + 1]].binding = words[position + 3];
        } else if (opcode == spv::OpTypeImage) {
            imageTypes.emplace(words[position + 1], position);
            positions.emplace(words[position + 1], position);
        } else if (opcode == spv::OpTypePointer) {
            pointers.emplace(words[position + 1], std::pair{words[position + 2], words[position + 3]});
            positions.emplace(words[position + 1], position);
        } else if (opcode == spv::OpVariable) {
            variables.emplace(words[position + 2], words[position + 1]);
        } else if (opcode == spv::OpTypeSampledImage) {
            sampledTypes.emplace(words[position + 2], words[position + 1]);
            positions.emplace(words[position + 1], position);
        }
    }

    // Every image type of a depth texture that is no depth image takes the depth image type of the same operands, and its pointer and sampled image types take theirs. A module declares each type once and a variable after its type, so a depth type that the module declares moves right after its plain type, and one that it lacks is declared there in an id past the bound of the module.
    std::uint32_t bound = words[kBoundWord];
    std::map<std::size_t, std::vector<std::uint32_t>> declarations;
    std::set<std::size_t> moved;
    std::map<std::uint32_t, std::uint32_t> depthTypes;
    std::map<std::uint32_t, std::uint32_t> depthPointers;
    std::map<std::uint32_t, std::uint32_t> depthSampledTypes;
    std::set<std::uint32_t> depthVariables;
    for (const auto& [variable, pointer] : variables) {
        const auto binding = bindings.find(variable);
        const auto pointee = pointers.find(pointer);
        if (binding == bindings.end() || std::ranges::find(depthBindings, binding->second) == depthBindings.end() || pointee == pointers.end() || !imageTypes.contains(pointee->second.second)) {
            continue;
        }

        const std::uint32_t imageType = pointee->second.second;
        const std::size_t imagePosition = imageTypes.at(imageType);
        if (words[imagePosition + 4] == 1) {
            continue;
        }

        if (!depthTypes.contains(imageType)) {
            const std::uint32_t count = words[imagePosition] >> 16;
            std::vector<std::uint32_t> depth(words.begin() + static_cast<std::ptrdiff_t>(imagePosition), words.begin() + static_cast<std::ptrdiff_t>(imagePosition + count));
            depth[4] = 1;
            const std::optional<std::uint32_t> same = findImageType(words, imageTypes, depth);
            depth[1] = same ? *same : bound++;
            if (same) {
                moved.insert(imageTypes.at(*same));
            }
            declarations[imagePosition].insert(declarations[imagePosition].end(), depth.begin(), depth.end());
            depthTypes.emplace(imageType, depth[1]);

            const auto sampledType = sampledTypes.find(imageType);
            if (sampledType != sampledTypes.end()) {
                const auto sameSampled = sampledTypes.find(depth[1]);
                const std::uint32_t depthSampled = sameSampled != sampledTypes.end() ? sameSampled->second : bound++;
                if (sameSampled == sampledTypes.end()) {
                    append(declarations[positions.at(sampledType->second)], spv::OpTypeSampledImage, {depthSampled, depth[1]});
                }
                depthSampledTypes.emplace(sampledType->second, depthSampled);
            }
        }

        if (!depthPointers.contains(pointer)) {
            const std::uint32_t depthType = depthTypes.at(imageType);
            const auto same = std::ranges::find(pointers, std::pair{pointee->second.first, depthType}, &std::pair<const std::uint32_t, std::pair<std::uint32_t, std::uint32_t>>::second);
            const std::uint32_t depthPointer = same != pointers.end() ? same->first : bound++;
            if (same != pointers.end()) {
                moved.insert(positions.at(depthPointer));
            }
            append(declarations[positions.at(pointer)], spv::OpTypePointer, {depthPointer, pointee->second.first, depthType});
            depthPointers.emplace(pointer, depthPointer);
        }
        depthVariables.insert(variable);
    }
    if (depthVariables.empty()) {
        return words;
    }

    // The variables, the images loaded from them, the sampled images made of those with the sampled image type of the plain image type, and the images taken back out of them take the depth types.
    std::vector<std::uint32_t> marked(words.begin(), words.begin() + static_cast<std::ptrdiff_t>(kHeaderWords));
    marked.reserve(words.size() + 32);
    std::set<std::uint32_t> loaded;
    std::set<std::uint32_t> sampled;
    for (std::size_t position = kHeaderWords; position < words.size(); position += words[position] >> 16) {
        const std::uint32_t count = words[position] >> 16;
        const std::uint32_t opcode = words[position] & 0xFFFF;
        if (moved.contains(position)) {
            continue;
        }

        const std::size_t start = marked.size();
        marked.insert(marked.end(), words.begin() + static_cast<std::ptrdiff_t>(position), words.begin() + static_cast<std::ptrdiff_t>(position + count));

        const auto declared = declarations.find(position);
        if (declared != declarations.end()) {
            marked.insert(marked.end(), declared->second.begin(), declared->second.end());
        }

        if (opcode == spv::OpVariable && depthVariables.contains(words[position + 2])) {
            marked[start + 1] = depthPointers.at(words[position + 1]);
        } else if (opcode == spv::OpLoad && depthVariables.contains(words[position + 3])) {
            marked[start + 1] = depthTypes.at(words[position + 1]);
            loaded.insert(words[position + 2]);
        } else if (opcode == spv::OpSampledImage && loaded.contains(words[position + 3]) && depthSampledTypes.contains(words[position + 1])) {
            marked[start + 1] = depthSampledTypes.at(words[position + 1]);
            sampled.insert(words[position + 2]);
        } else if (opcode == spv::OpImage && sampled.contains(words[position + 3])) {
            marked[start + 1] = depthTypes.at(words[position + 1]);
        }
    }
    marked[kBoundWord] = bound;
    return marked;
}

std::vector<std::uint32_t> SpirvPatcher::removeUnreadCalls(const std::vector<std::uint32_t>& words) {
    const std::map<std::uint32_t, Effects> effects = findEffects(words);

    // A call leaves when its callee changes nothing that the caller sees and no instruction reads its result, while the names and decorations of the result go with it.
    std::set<std::uint32_t> calls;
    for (std::size_t position = kHeaderWords; position < words.size(); position += words[position] >> 16) {
        if ((words[position] & 0xFFFF) != spv::OpFunctionCall) {
            continue;
        }

        const auto callee = effects.find(words[position + 3]);
        if (callee != effects.end() && !callee->second.outside && !callee->second.parameters) {
            calls.insert(words[position + 2]);
        }
    }
    if (calls.empty()) {
        return words;
    }
    // clang-format off
    forEachUse(words, [&calls](std::uint32_t, std::size_t, std::uint32_t id) { calls.erase(id); });
    // clang-format on
    if (calls.empty()) {
        return words;
    }

    std::vector<std::uint32_t> removed(words.begin(), words.begin() + static_cast<std::ptrdiff_t>(kHeaderWords));
    removed.reserve(words.size());
    for (std::size_t position = kHeaderWords; position < words.size(); position += words[position] >> 16) {
        const std::uint32_t count = words[position] >> 16;
        const std::uint32_t opcode = words[position] & 0xFFFF;
        const bool call = opcode == spv::OpFunctionCall && calls.contains(words[position + 2]);
        const bool annotation = isAnnotation(opcode) && count >= 2 && calls.contains(words[position + 1]);
        if (!call && !annotation) {
            removed.insert(removed.end(), words.begin() + static_cast<std::ptrdiff_t>(position), words.begin() + static_cast<std::ptrdiff_t>(position + count));
        }
    }
    return removed;
}

std::vector<std::uint32_t> SpirvPatcher::removeUnreadVariables(const std::vector<std::uint32_t>& words) {
    std::set<std::uint32_t> unread;
    for (std::size_t position = kHeaderWords; position < words.size(); position += words[position] >> 16) {
        if ((words[position] & 0xFFFF) == spv::OpVariable && words[position + 3] == spv::StorageClassPrivate) {
            unread.insert(words[position + 2]);
        }
    }

    if (unread.empty()) {
        return words;
    }
    // Every use besides the place that a store writes keeps the variable.
    // clang-format off
    forEachUse(words, [&unread](std::uint32_t opcode, std::size_t word, std::uint32_t id) {
        if (opcode != spv::OpStore || word != 1) {
            unread.erase(id);
        }
    });
    // clang-format on
    if (unread.empty()) {
        return words;
    }

    std::vector<std::uint32_t> removed(words.begin(), words.begin() + static_cast<std::ptrdiff_t>(kHeaderWords));
    removed.reserve(words.size());
    for (std::size_t position = kHeaderWords; position < words.size(); position += words[position] >> 16) {
        const std::uint32_t count = words[position] >> 16;
        const std::uint32_t opcode = words[position] & 0xFFFF;
        const bool variable = opcode == spv::OpVariable && unread.contains(words[position + 2]);
        const bool use = (opcode == spv::OpStore || isAnnotation(opcode)) && count >= 2 && unread.contains(words[position + 1]);
        if (!variable && !use) {
            removed.insert(removed.end(), words.begin() + static_cast<std::ptrdiff_t>(position), words.begin() + static_cast<std::ptrdiff_t>(position + count));
        }
    }
    return removed;
}

// Only SPIRV-Tools knows which words of an instruction are ids and which are plain numbers, such as the value of a constant, which may equal an id.
void SpirvPatcher::forEachUse(const std::vector<std::uint32_t>& words, const std::function<void(std::uint32_t, std::size_t, std::uint32_t)>& visit) {
    const std::unique_ptr<spv_context_t, decltype(&spvContextDestroy)> context(spvContextCreate(SPV_ENV_UNIVERSAL_1_3), &spvContextDestroy);
    auto* const visitor = const_cast<void*>(static_cast<const void*>(&visit));
    if (spvBinaryParse(context.get(), visitor, words.data(), words.size(), nullptr, &SpirvPatcher::visitInstruction, nullptr) != SPV_SUCCESS) {
        throw std::runtime_error("SPIRV-Tools cannot read a stage that glslang compiled.");
    }
}

spv_result_t SpirvPatcher::visitInstruction(void* visitor, const spv_parsed_instruction_t* instruction) {
    const auto& visit = *static_cast<const std::function<void(std::uint32_t, std::size_t, std::uint32_t)>*>(visitor);
    if (isAnnotation(instruction->opcode) || instruction->opcode == spv::OpLine) {
        return SPV_SUCCESS;
    }

    for (const spv_parsed_operand_t& operand : std::span(instruction->operands, instruction->num_operands)) {
        const bool id = operand.type == SPV_OPERAND_TYPE_ID || operand.type == SPV_OPERAND_TYPE_TYPE_ID || operand.type == SPV_OPERAND_TYPE_MEMORY_SEMANTICS_ID || operand.type == SPV_OPERAND_TYPE_SCOPE_ID;
        if (id) {
            visit(instruction->opcode, operand.offset, instruction->words[operand.offset]);
        }
    }
    return SPV_SUCCESS;
}

// The effects of every function, which take the effects of the functions it calls until no function gains one, since a module may declare a callee after its caller.
std::map<std::uint32_t, SpirvPatcher::Effects> SpirvPatcher::findEffects(const std::vector<std::uint32_t>& words) {
    std::uint32_t glsl = 0;
    std::uint32_t function = 0;
    std::map<std::uint32_t, Root> roots;
    std::map<std::uint32_t, Effects> effects;
    std::map<std::uint32_t, std::vector<Call>> calls;
    for (std::size_t position = kHeaderWords; position < words.size(); position += words[position] >> 16) {
        const std::uint32_t count = words[position] >> 16;
        const std::uint32_t opcode = words[position] & 0xFFFF;
        if (opcode == spv::OpExtInstImport && readLiteral(words, position + 2, count - 2) == "GLSL.std.450") {
            glsl = words[position + 1];
        } else if (opcode == spv::OpFunction) {
            function = words[position + 2];
            effects[function] = {};
        } else if (opcode == spv::OpVariable) {
            roots[words[position + 2]] = {.storage = words[position + 3]};
        } else if (opcode == spv::OpFunctionParameter) {
            roots[words[position + 2]] = {.parameter = true};
        } else if ((opcode == spv::OpAccessChain || opcode == spv::OpInBoundsAccessChain || opcode == spv::OpPtrAccessChain || opcode == spv::OpInBoundsPtrAccessChain || opcode == spv::OpCopyObject) && roots.contains(words[position + 3])) {
            roots[words[position + 2]] = roots.at(words[position + 3]);
        } else if (opcode == spv::OpStore || opcode == spv::OpCopyMemory || opcode == spv::OpCopyMemorySized || opcode == spv::OpCooperativeMatrixStoreKHR) {
            addWrite(effects[function], roots, words[position + 1]);
        } else if (opcode == spv::OpExtInst && words[position + 3] == glsl && (words[position + 4] == GLSLstd450Modf || words[position + 4] == GLSLstd450Frexp)) {
            addWrite(effects[function], roots, words[position + 6]);
        } else if (opcode == spv::OpFunctionCall) {
            Call call{.callee = words[position + 3]};
            for (std::size_t argument = position + 4; argument < position + count; ++argument) {
                const auto root = roots.find(words[argument]);
                call.passesParameter = call.passesParameter || (root != roots.end() && root->second.parameter);
                call.passesOutside = call.passesOutside || (root != roots.end() && !root->second.parameter && root->second.storage != spv::StorageClassFunction);
            }
            calls[function].push_back(call);
        } else if (changesOtherInvocations(opcode)) {
            effects[function].outside = true;
        }
    }

    // A callee that the module lacks changes everything, and one that writes what its parameters point to writes what the caller passes it.
    bool gained = true;
    while (gained) {
        gained = false;
        for (const auto& [caller, made] : calls) {
            Effects& caught = effects[caller];
            for (const Call& call : made) {
                const auto callee = effects.find(call.callee);
                const bool outside = callee == effects.end() || callee->second.outside || (callee->second.parameters && call.passesOutside);
                const bool parameters = callee != effects.end() && callee->second.parameters && call.passesParameter;
                gained = gained || (outside && !caught.outside) || (parameters && !caught.parameters);
                caught.outside = caught.outside || outside;
                caught.parameters = caught.parameters || parameters;
            }
        }
    }
    return effects;
}

// A write through a pointer whose variable the function cannot tell is a write outside it.
void SpirvPatcher::addWrite(Effects& effects, const std::map<std::uint32_t, Root>& roots, std::uint32_t pointer) {
    const auto root = roots.find(pointer);
    if (root == roots.end()) {
        effects.outside = true;
    } else if (root->second.parameter) {
        effects.parameters = true;
    } else if (root->second.storage != spv::StorageClassFunction) {
        effects.outside = true;
    }
}

bool SpirvPatcher::changesOtherInvocations(std::uint32_t opcode) noexcept {
    switch (static_cast<spv::Op>(opcode)) {
    case spv::OpKill:
    case spv::OpTerminateInvocation:
    case spv::OpDemoteToHelperInvocation:
    case spv::OpImageWrite:
    case spv::OpAtomicLoad:
    case spv::OpAtomicStore:
    case spv::OpAtomicExchange:
    case spv::OpAtomicCompareExchange:
    case spv::OpAtomicCompareExchangeWeak:
    case spv::OpAtomicIIncrement:
    case spv::OpAtomicIDecrement:
    case spv::OpAtomicIAdd:
    case spv::OpAtomicISub:
    case spv::OpAtomicSMin:
    case spv::OpAtomicUMin:
    case spv::OpAtomicSMax:
    case spv::OpAtomicUMax:
    case spv::OpAtomicAnd:
    case spv::OpAtomicOr:
    case spv::OpAtomicXor:
    case spv::OpAtomicFlagTestAndSet:
    case spv::OpAtomicFlagClear:
    case spv::OpAtomicFAddEXT:
    case spv::OpAtomicFMinEXT:
    case spv::OpAtomicFMaxEXT:
    case spv::OpControlBarrier:
    case spv::OpMemoryBarrier:
    case spv::OpEmitVertex:
    case spv::OpEndPrimitive:
    case spv::OpEmitStreamVertex:
    case spv::OpEndStreamPrimitive:
    case spv::OpSetMeshOutputsEXT:
    case spv::OpEmitMeshTasksEXT:
    case spv::OpBeginInvocationInterlockEXT:
    case spv::OpEndInvocationInterlockEXT:
    case spv::OpTraceRayKHR:
    case spv::OpTraceNV:
    case spv::OpExecuteCallableKHR:
    case spv::OpExecuteCallableNV:
    case spv::OpReportIntersectionKHR:
    case spv::OpIgnoreIntersectionKHR:
    case spv::OpIgnoreIntersectionNV:
    case spv::OpTerminateRayKHR:
    case spv::OpTerminateRayNV:
    case spv::OpRayQueryInitializeKHR:
    case spv::OpRayQueryTerminateKHR:
    case spv::OpRayQueryGenerateIntersectionKHR:
    case spv::OpRayQueryConfirmIntersectionKHR:
    case spv::OpRayQueryProceedKHR:
        return true;
    default:
        return false;
    }
}

bool SpirvPatcher::isAnnotation(std::uint32_t opcode) noexcept {
    return opcode == spv::OpName || opcode == spv::OpDecorate || opcode == spv::OpDecorateId || opcode == spv::OpDecorateString;
}

std::optional<std::uint32_t> SpirvPatcher::findImageType(const std::vector<std::uint32_t>& words, const std::map<std::uint32_t, std::size_t>& imageTypes, const std::vector<std::uint32_t>& wanted) {
    // Two image types are the same when every word after their result ids matches.
    for (const auto& [type, position] : imageTypes) {
        const bool sameCount = (words[position] >> 16) == wanted.size();
        if (sameCount && std::equal(wanted.begin() + 2, wanted.end(), words.begin() + static_cast<std::ptrdiff_t>(position + 2))) {
            return type;
        }
    }
    return std::nullopt;
}

std::string SpirvPatcher::readLiteral(const std::vector<std::uint32_t>& words, std::size_t position, std::size_t count) {
    // A literal string packs four characters into every word, the first in the lowest byte, and ends with a null character.
    std::string text;
    for (std::size_t index = 0; index < count * 4; ++index) {
        const auto character = static_cast<char>(words[position + index / 4] >> (8 * (index % 4)));
        if (character == '\0') {
            break;
        }
        text += character;
    }
    return text;
}

void SpirvPatcher::append(std::vector<std::uint32_t>& words, std::uint32_t opcode, std::initializer_list<std::uint32_t> operands) {
    words.push_back(static_cast<std::uint32_t>(operands.size() + 1) << 16 | opcode);
    words.insert(words.end(), operands);
}

} // namespace haylen::shaderc
