#include "LoopRewriter.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>

#include <glslang/MachineIndependent/SymbolTable.h>
#include <glslang/MachineIndependent/localintermediate.h>

namespace haylen::shaderc {

// Finds the largest id of the symbols of a tree, which the flags take theirs after, and the "continue" and "return" statements inside loops.
class LoopRewriter::Scanner : public glslang::TIntermTraverser {
  public:
    Scanner() : glslang::TIntermTraverser(true, false, true) {}

    void visitSymbol(glslang::TIntermSymbol* symbol) override {
        largestId = std::max(largestId, symbol->getId());
    }

    bool visitLoop(glslang::TVisit visit, glslang::TIntermLoop*) override {
        if (visit == glslang::EvPreVisit) {
            switches.push_back(0);
        } else {
            switches.pop_back();
        }
        return true;
    }

    bool visitSwitch(glslang::TVisit visit, glslang::TIntermSwitch*) override {
        if (!switches.empty()) {
            switches.back() += visit == glslang::EvPreVisit ? 1 : -1;
        }
        return true;
    }

    bool visitBranch(glslang::TVisit visit, glslang::TIntermBranch* branch) override {
        if (visit != glslang::EvPreVisit || switches.empty()) {
            return true;
        }
        const bool continues = branch->getFlowOp() == glslang::EOpContinue;
        found.leaves = found.leaves || continues || branch->getFlowOp() == glslang::EOpReturn;
        found.continuesInSwitch = found.continuesInSwitch || (continues && switches.back() > 0);
        return true;
    }

    long long largestId = 0;
    Found found;

  private:
    // The switches open in each loop around the current node.
    std::vector<int> switches;
};

LoopRewriter::Found LoopRewriter::find(glslang::TIntermediate& intermediate) {
    Scanner scanner;
    intermediate.getTreeRoot()->traverse(&scanner);
    return scanner.found;
}

void LoopRewriter::rewrite(glslang::TIntermediate& intermediate) {
    LoopRewriter rewriter(intermediate);
    for (TIntermNode* node : intermediate.getTreeRoot()->getAsAggregate()->getSequence()) {
        glslang::TIntermAggregate* definition = node->getAsAggregate();
        if (definition != nullptr && definition->getOp() == glslang::EOpFunction) {
            rewriter.rewriteFunction(*definition);
        }
    }
}

LoopRewriter::LoopRewriter(glslang::TIntermediate& tree) : intermediate(tree) {
    Scanner scanner;
    intermediate.getTreeRoot()->traverse(&scanner);
    nextId = scanner.largestId + 1;
}

bool LoopRewriter::isBlock(const TIntermNode* node) {
    const glslang::TIntermAggregate* aggregate = node == nullptr ? nullptr : node->getAsAggregate();
    return aggregate != nullptr && (aggregate->getOp() == glslang::EOpSequence || aggregate->getOp() == glslang::EOpScope);
}

void LoopRewriter::rewriteFunction(glslang::TIntermAggregate& definition) {
    // The parameters come first and the body after them, which a function with an empty body leaves out.
    glslang::TIntermSequence& parts = definition.getSequence();
    if (parts.size() < 2 || !isBlock(parts[1])) {
        return;
    }

    function = Function{.type = &definition.getType()};
    glslang::TIntermAggregate& body = *parts[1]->getAsAggregate();
    Exits exits;
    rewriteSequence(body, exits);

    // Every flag starts lowered, in a statement of its own at the start of the function.
    glslang::TIntermSequence& statements = body.getSequence();
    for (glslang::TVariable* flag : function.flags) {
        statements.insert(statements.begin(), setFlag(flag, false, body));
    }
}

TIntermNode* LoopRewriter::rewriteStatement(TIntermNode* node, Exits& exits) {
    if (node == nullptr) {
        return nullptr;
    }
    if (glslang::TIntermBranch* branch = node->getAsBranchNode()) {
        return rewriteBranch(*branch, exits);
    }
    if (glslang::TIntermLoop* inner = node->getAsLoopNode()) {
        return rewriteLoop(*inner, exits);
    }
    if (glslang::TIntermSwitch* choice = node->getAsSwitchNode()) {
        rewriteSwitch(*choice, exits);
        return node;
    }
    if (isBlock(node)) {
        rewriteSequence(*node->getAsAggregate(), exits);
        return node;
    }

    glslang::TIntermSelection* selection = node->getAsSelectionNode();
    if (selection == nullptr) {
        return node;
    }
    Exits taken;
    Exits other;
    TIntermNode* trueBlock = rewriteStatement(selection->getTrueBlock(), taken);
    TIntermNode* falseBlock = rewriteStatement(selection->getFalseBlock(), other);
    if (trueBlock != selection->getTrueBlock()) {
        selection->setTrueBlock(wrap(trueBlock));
    }
    if (falseBlock != selection->getFalseBlock()) {
        selection->setFalseBlock(wrap(falseBlock));
    }
    exits.continued = taken.continued || other.continued;
    exits.returned = taken.returned || other.returned;
    return node;
}

void LoopRewriter::rewriteSequence(glslang::TIntermAggregate& sequence, Exits& exits) {
    glslang::TIntermSequence& statements = sequence.getSequence();
    for (std::size_t index = 0; index < statements.size(); ++index) {
        Exits raised;
        statements[index] = rewriteStatement(statements[index], raised);
        const TIntermNode& place = *statements[index];
        const auto next = statements.begin() + static_cast<std::ptrdiff_t>(index) + 1;

        // A "return" that left a loop goes on leaving every loop and switch around it, and returns once none is left.
        if (raised.returned) {
            TIntermNode* onward = breakable != nullptr ? leave(place) : finish(place);
            if (breakable != nullptr) {
                breakable->carriesReturn = true;
            }
            statements.insert(next, intermediate.addSelection(read(function.returned, place), {onward, nullptr}, place.getLoc()));
            ++index;
        }
        if (!raised.continued) {
            continue;
        }

        // Inside a switch, a raised flag of "continue" leaves the switch, and after the switch the flag goes on as the switch left it.
        const auto rest = statements.begin() + static_cast<std::ptrdiff_t>(index) + 1;
        if (breakable != loop) {
            breakable->carriesContinue = true;
            statements.insert(rest, intermediate.addSelection(read(loop->continued, place), {leave(place), nullptr}, place.getLoc()));
            ++index;
            continue;
        }

        // In the loop, the statements after one that may raise the flag of "continue" run only while the flag is lowered.
        exits.continued = true;
        if (rest == statements.end()) {
            return;
        }
        glslang::TIntermAggregate* guarded = makeBlock(**rest);
        guarded->getSequence().assign(rest, statements.end());
        statements.erase(rest, statements.end());
        Exits inner;
        rewriteSequence(*guarded, inner);
        glslang::TIntermTyped* lowered = intermediate.addUnaryMath(glslang::EOpLogicalNot, read(loop->continued, place), place.getLoc());
        statements.push_back(intermediate.addSelection(lowered, {guarded, nullptr}, place.getLoc()));
        return;
    }
}

TIntermNode* LoopRewriter::rewriteBranch(glslang::TIntermBranch& branch, Exits& exits) {
    if (branch.getFlowOp() == glslang::EOpContinue) {
        if (loop->continued == nullptr) {
            loop->continued = makeFlag("haylen_loop_continued");
        }
        glslang::TIntermAggregate* block = makeBlock(branch);
        block->getSequence().push_back(setFlag(loop->continued, true, branch));
        if (breakable != loop) {
            breakable->carriesContinue = true;
            block->getSequence().push_back(leave(branch));
            return block;
        }
        exits.continued = true;
        return block;
    }
    if (branch.getFlowOp() != glslang::EOpReturn || loop == nullptr) {
        return &branch;
    }

    // The value of the "return" waits in a variable of the type of the function until the "return" that the rewrite adds after the loops.
    if (function.returned == nullptr) {
        function.returned = makeFlag("haylen_loop_returned");
    }
    glslang::TIntermAggregate* block = makeBlock(branch);
    if (branch.getExpression() != nullptr) {
        if (function.result == nullptr) {
            glslang::TType type;
            type.shallowCopy(*function.type);
            type.getQualifier().makeTemporary();
            function.result = makeVariable("haylen_loop_result", type);
        }
        block->getSequence().push_back(intermediate.addAssign(glslang::EOpAssign, read(function.result, branch), branch.getExpression(), branch.getLoc()));
    }
    block->getSequence().push_back(setFlag(function.returned, true, branch));
    block->getSequence().push_back(leave(branch));
    breakable->carriesReturn = true;
    return block;
}

TIntermNode* LoopRewriter::rewriteLoop(glslang::TIntermLoop& node, Exits& exits) {
    Breakable own{.loop = true};
    Breakable* const outerLoop = loop;
    Breakable* const outerBreakable = breakable;
    loop = &own;
    breakable = &own;
    Exits inner;
    TIntermNode* body = rewriteStatement(node.getBody(), inner);
    loop = outerLoop;
    breakable = outerBreakable;
    exits.returned = own.carriesReturn;

    // The flag of "continue" lowers at the start of every pass through the loop.
    if (own.continued != nullptr) {
        if (!isBlock(body)) {
            glslang::TIntermAggregate* block = makeBlock(node);
            if (body != nullptr) {
                block->getSequence().push_back(body);
            }
            body = block;
        }
        glslang::TIntermSequence& statements = body->getAsAggregate()->getSequence();
        statements.insert(statements.begin(), setFlag(own.continued, false, node));
    }
    if (body == node.getBody()) {
        return &node;
    }

    // A loop keeps its body for good, so a loop whose body became another node is made again with the controls of the source.
    glslang::TIntermLoop* made = intermediate.addLoop(body, node.getTest(), node.getTerminal(), node.testFirst(), node.getLoc());
    made->setLoopDependency(node.getLoopDependency());
    made->setMinIterations(node.getMinIterations());
    made->setMaxIterations(node.getMaxIterations());
    made->setIterationMultiple(node.getIterationMultiple());
    made->setPeelCount(node.getPeelCount());
    made->setPartialCount(node.getPartialCount());
    made->setMultipleWaitQueuesQCOM(node.getMultipleWaitQueuesQCOM());
    if (node.getUnroll()) {
        made->setUnroll();
    }
    if (node.getDontUnroll()) {
        made->setDontUnroll();
    }
    return made;
}

void LoopRewriter::rewriteSwitch(glslang::TIntermSwitch& choice, Exits& exits) {
    Breakable own;
    Breakable* const outer = breakable;
    breakable = &own;
    Exits inner;
    rewriteSequence(*choice.getBody(), inner);
    breakable = outer;
    exits.continued = own.carriesContinue;
    exits.returned = own.carriesReturn;
}

glslang::TVariable* LoopRewriter::makeVariable(const char* name, const glslang::TType& type) {
    auto* variable = new glslang::TVariable(glslang::NewPoolTString(name), type);
    variable->setUniqueId(nextId);
    ++nextId;
    return variable;
}

glslang::TVariable* LoopRewriter::makeFlag(const char* name) {
    glslang::TVariable* flag = makeVariable(name, glslang::TType(glslang::EbtBool, glslang::EvqTemporary));
    function.flags.push_back(flag);
    return flag;
}

glslang::TIntermTyped* LoopRewriter::read(glslang::TVariable* variable, const TIntermNode& place) {
    return intermediate.addSymbol(*variable, place.getLoc());
}

glslang::TIntermTyped* LoopRewriter::setFlag(glslang::TVariable* flag, bool value, const TIntermNode& place) {
    return intermediate.addAssign(glslang::EOpAssign, read(flag, place), intermediate.addConstantUnion(value, place.getLoc()), place.getLoc());
}

TIntermNode* LoopRewriter::leave(const TIntermNode& place) {
    return intermediate.addBranch(glslang::EOpBreak, place.getLoc());
}

TIntermNode* LoopRewriter::finish(const TIntermNode& place) {
    if (function.result == nullptr) {
        return intermediate.addBranch(glslang::EOpReturn, place.getLoc());
    }
    return intermediate.addBranch(glslang::EOpReturn, read(function.result, place), place.getLoc());
}

glslang::TIntermAggregate* LoopRewriter::makeBlock(const TIntermNode& place) {
    glslang::TIntermAggregate* block = intermediate.makeAggregate(place.getLoc());
    block->setOperator(glslang::EOpSequence);
    return block;
}

glslang::TIntermTyped* LoopRewriter::wrap(TIntermNode* node) {
    if (glslang::TIntermTyped* typed = node->getAsTyped()) {
        return typed;
    }
    glslang::TIntermAggregate* block = makeBlock(*node);
    block->getSequence().push_back(node);
    return block;
}

} // namespace haylen::shaderc
