#pragma once

#include <vector>

// The nodes of the trees of glslang live outside its namespace.
class TIntermNode;

namespace glslang {
class TIntermediate;
class TIntermAggregate;
class TIntermBranch;
class TIntermLoop;
class TIntermSwitch;
class TIntermTyped;
class TType;
class TVariable;
} // namespace glslang

namespace haylen::shaderc {

// Rewrites every "continue" and every "return" inside a loop of a stage into flags and "break" statements with the same meaning, for the targets of OpenGL ES, whose compilers on some devices compile those forms wrong, and for HLSL of shader model 5.0, whose compiler refuses a "continue" inside a "switch". The tree keeps its meaning, so the stage compiles from the source as it is written.
class LoopRewriter {
  public:
    // What the loops of a stage hold: a "continue" or a "return", and a "continue" that stands in a "switch" of its loop.
    struct Found {
        bool leaves = false;
        bool continuesInSwitch = false;
    };

    [[nodiscard]] static Found find(glslang::TIntermediate& intermediate);

    // Rewrites the tree of a stage, whose shader has to own the pool of memory of the thread, as it does right after it parsed.
    static void rewrite(glslang::TIntermediate& intermediate);

  private:
    // The flags that a statement may leave raised when the next statement runs.
    struct Exits {
        bool continued = false;
        bool returned = false;
    };

    // A loop or a switch, which a "break" leaves, with the flags that the "break" statements leaving it raise.
    struct Breakable {
        bool loop = false;
        glslang::TVariable* continued = nullptr;
        bool carriesContinue = false;
        bool carriesReturn = false;
    };

    // The function that the rewrite is in, with the flag and the value of the "return" statements that it moves out of its loops.
    struct Function {
        const glslang::TType* type = nullptr;
        glslang::TVariable* returned = nullptr;
        glslang::TVariable* result = nullptr;
        std::vector<glslang::TVariable*> flags;
    };

    class Scanner;

    explicit LoopRewriter(glslang::TIntermediate& tree);

    [[nodiscard]] static bool isBlock(const TIntermNode* node);
    void rewriteFunction(glslang::TIntermAggregate& definition);
    [[nodiscard]] TIntermNode* rewriteStatement(TIntermNode* node, Exits& exits);
    void rewriteSequence(glslang::TIntermAggregate& sequence, Exits& exits);
    [[nodiscard]] TIntermNode* rewriteBranch(glslang::TIntermBranch& branch, Exits& exits);
    [[nodiscard]] TIntermNode* rewriteLoop(glslang::TIntermLoop& node, Exits& exits);
    void rewriteSwitch(glslang::TIntermSwitch& choice, Exits& exits);

    [[nodiscard]] glslang::TVariable* makeVariable(const char* name, const glslang::TType& type);
    [[nodiscard]] glslang::TVariable* makeFlag(const char* name);
    [[nodiscard]] glslang::TIntermTyped* read(glslang::TVariable* variable, const TIntermNode& place);
    [[nodiscard]] glslang::TIntermTyped* setFlag(glslang::TVariable* flag, bool value, const TIntermNode& place);
    [[nodiscard]] TIntermNode* leave(const TIntermNode& place);
    [[nodiscard]] TIntermNode* finish(const TIntermNode& place);
    [[nodiscard]] glslang::TIntermAggregate* makeBlock(const TIntermNode& place);
    [[nodiscard]] glslang::TIntermTyped* wrap(TIntermNode* node);

    glslang::TIntermediate& intermediate;
    long long nextId = 0;
    Function function;
    Breakable* loop = nullptr;
    Breakable* breakable = nullptr;
};

} // namespace haylen::shaderc
