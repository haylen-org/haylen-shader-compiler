#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "JsonValue.hpp"
#include "SourceFile.hpp"
#include "VariantsParser.hpp"
#include "haylen/shaderc/Diagnostic.hpp"

namespace haylen::shaderc {

// Writes a material graph, a `.materialgraph` file of typed nodes with stable ids, as a shader of a contract of the shader library of Haylen: a surface, an unlit surface, a toon surface, hair, particles, a sky dome, a volume of fog or a post material. It checks the graph, infers the size of every value, expands its subgraphs, folds the nodes whose inputs are constants, writes each distinct expression once, leaves out the nodes that reach no output and writes the nodes in a canonical order, so two files of the same graph give the same source.
class MaterialGraphWriter {
  public:
    // The most textures a graph reads, at the bindings 0 to 4 of a surface and 5 to 9 of a post material.
    static constexpr std::size_t kMaxTextures = 5;

    // The most steps of a march along a ray, which a graph gives in the "steps" of a node.
    static constexpr int kMaxSteps = 256;

    // The source that a graph writes, with the line of the graph that each line of the source comes from, so a mistake of the code names the node or the function that wrote it, and the features that the graph names in its `features`, if it has them.
    struct Source {
        std::string text;
        std::vector<int> lines;
        std::optional<std::vector<std::string>> features;
    };

    // Reads a file of the shader library by the path that "@include" names, or gives nothing for a file that no include folder holds.
    using LibraryReader = std::function<std::optional<SourceFile>(std::string_view include)>;

    // Throws `CompileError` with every mistake of the graph, each at the place of its node in the file. The variants of an output derive from the "@variants *" tags of the library it includes, which the reader reads.
    [[nodiscard]] static Source write(const JsonValue& document, const std::string& file, const LibraryReader& readLibrary);

  private:
    // Where the code of a node runs: the vertex hook of a surface, its surface hook, a post material, or a field, a function of a point of the world that a march or a fog reads at many points of one pixel.
    enum class Context { Vertex, Fragment, Post, Field };

    static constexpr unsigned kVertex = 1;
    static constexpr unsigned kFragment = 2;
    static constexpr unsigned kPost = 4;
    static constexpr unsigned kField = 8;
    static constexpr unsigned kAnywhere = kVertex | kFragment | kPost | kField;
    static constexpr unsigned kWorld = kVertex | kFragment | kField;
    static constexpr unsigned kPixel = kFragment | kField;

    // How a node computes its value from its inputs when they are all constants.
    enum class Fold { None, Componentwise, Dot, Length, Distance, Normalize, Cross, Combine };

    // How the variants of an output come: from the library it includes, from the surface contract, the unlit ones of the contract, or the lit ones with the layers that the shading models need.
    enum class Variants { Library, Contract, Unlit, Layered };

    // An input of a kind of node: its name, the size it takes, or 0 for a size that follows the widest generic input, the constant or the node without inputs whose value it takes when the graph leaves it out, if any, and whether it is a field, which the node reads at many points.
    struct Input {
        std::string_view name;
        int size = 0;
        std::optional<float> fallback;
        std::string_view source;
        bool field = false;

        static constexpr Input generic(std::string_view name, std::optional<float> fallback = std::nullopt) {
            return {.name = name, .size = 0, .fallback = fallback, .source = {}, .field = false};
        }

        static constexpr Input sized(std::string_view name, int size, std::optional<float> fallback = std::nullopt) {
            return {.name = name, .size = size, .fallback = fallback, .source = {}, .field = false};
        }

        static constexpr Input linked(std::string_view name, int size, std::string_view source) {
            return {.name = name, .size = size, .fallback = std::nullopt, .source = source, .field = false};
        }

        static constexpr Input sampled(std::string_view name) {
            return {.name = name, .size = 1, .fallback = std::nullopt, .source = {}, .field = true};
        }
    };

    // A kind of node: its inputs, the size of its value, or 0 for the size of its generic inputs, its code with its inputs as "{0}", "{1}" and on and its texture after them, the contexts it runs in, its code in a post material where it differs or where it reads the image of the pass, the helpers it needs, how it folds, and whether it reads a texture, which a post material may leave out to read its image.
    struct Kind {
        std::string_view name;
        std::vector<Input> inputs;
        int size = 0;
        std::string_view code;
        unsigned contexts = kAnywhere;
        std::string_view post;
        std::vector<std::string_view> helpers;
        Fold fold = Fold::None;
        float (*component)(float, float, float) = nullptr;
        bool texture = false;
        bool image = false;
        std::vector<std::string_view> outputs;
    };

    // An input of an output of the graph: the field of the contract it fills with the statement that fills it, its size and the context it runs in.
    struct Field {
        std::string_view name;
        int size = 0;
        std::string_view statement;
        Context context = Context::Fragment;
        bool field = false;
    };

    // A kind of output: the library it includes, its fields, the lines that its hooks start with, the variants it compiles and whether it marches a field.
    struct Family {
        std::string_view name;
        std::string_view include;
        std::vector<Field> fields;
        std::string_view vertexStart;
        std::string_view fragmentStart;
        std::string_view vertexBlock;
        std::string_view fragmentBlock;
        Variants variants = Variants::Contract;
        bool post = false;
    };

    struct Helper {
        std::string_view name;
        std::vector<std::string_view> needs;
        std::string_view text;
    };

    // A parameter of the material, a member of its uniform block or a texture.
    struct Parameter {
        std::string name;
        int size = 0;
        bool texture = false;
        const JsonValue* json = nullptr;
    };

    // A typed input or output of a subgraph or a function.
    struct Port {
        std::string name;
        int size = 0;
    };

    // A function of typed GLSL that the graph declares, with each line of its code and the line of the graph that holds it.
    struct Function {
        std::string name;
        std::vector<Port> inputs;
        int size = 0;
        std::vector<std::pair<std::string, int>> code;
        const JsonValue* json = nullptr;
    };

    struct Graph;

    struct Node {
        std::string id;
        const Kind* kind = nullptr;
        const Family* family = nullptr;
        const Graph* subgraph = nullptr;
        const Function* function = nullptr;
        const JsonValue* json = nullptr;
        std::string texture;
        std::string input;
        int steps = 0;
        bool returns = false;
    };

    // The top graph or a subgraph: its nodes, the ports of a subgraph and its output, the output node of the top graph or the "return" node of a subgraph.
    struct Graph {
        std::string name;
        std::map<std::string, Node, std::less<>> nodes;
        std::vector<Port> inputs;
        std::vector<Port> outputs;
        const Node* output = nullptr;
        const JsonValue* json = nullptr;
    };

    // A value of the graph: a constant of up to four numbers or the code of an expression, with its size.
    struct Value {
        int size = 1;
        std::optional<std::array<float, 4>> constant;
        std::string code;
    };

    // Where a node is evaluated: the graph that holds it, the prefix of its values, and for a subgraph the node that calls it in the frame of its caller.
    struct Frame {
        const Graph* graph = nullptr;
        std::string prefix;
        const Frame* caller = nullptr;
        const Node* call = nullptr;
    };

    // The state of the writing of one hook or field: its context, the code of each node once it is written, the lines with the lines of the graph they come from, the expressions it holds, what it reads, the functions of its fields and marches, the field of each march and the nodes on the path being evaluated.
    struct StageState {
        Context context = Context::Fragment;
        std::map<std::string, Value, std::less<>> values;
        std::map<std::string, std::string, std::less<>> expressions;
        std::vector<std::pair<std::string, int>> lines;
        std::set<std::string> helpers;
        std::set<std::string> parameters;
        std::set<std::string> functions;
        std::vector<std::pair<std::string, int>> fieldCode;
        std::map<std::string, std::string, std::less<>> marches;
        std::vector<std::string> visiting;
        int fieldCount = 0;
        bool readsDepth = false;
        bool readsNormals = false;
    };

    static const std::vector<Kind> kKinds;
    static const std::vector<Family> kFamilies;
    static const std::vector<Helper> kHelpers;

    // An attribute of the mesh that the variants of a surface take, and the words by which the code of a graph reads it.
    struct Attribute {
        std::string_view feature;
        std::vector<std::string_view> words;
    };

    static const std::vector<Attribute> kAttributes;

    std::string file;
    std::optional<std::vector<std::string>> features;
    std::map<std::string, Parameter, std::less<>> parameters;
    std::map<std::string, Function, std::less<>> functions;
    std::map<std::string, Graph, std::less<>> subgraphs;
    Graph top;
    std::vector<Diagnostic> errors;

    explicit MaterialGraphWriter(std::string name);

    void readFeatures(const JsonValue& document);
    void readParameters(const JsonValue& document);
    void readFunctions(const JsonValue& document);
    void readSubgraphs(const JsonValue& document);
    [[nodiscard]] bool checkName(const std::string& name, const JsonValue& place, std::string_view what);
    [[nodiscard]] std::vector<Port> readPorts(const JsonValue& owner, std::string_view key, std::string_view what);
    void readNodes(Graph& graph, const JsonValue& list);
    void writeHook(StageState& state, const Frame& frame);
    [[nodiscard]] std::optional<Value> resolve(StageState& state, const Frame& frame, const JsonValue& link, int size, const Node& node, std::string_view input);
    [[nodiscard]] std::optional<Value> evaluate(StageState& state, const Frame& frame, const Node& node, std::string_view output, const JsonValue& place);
    [[nodiscard]] std::optional<Value> evaluateInput(StageState& state, const Frame& frame, const Node& node);
    [[nodiscard]] std::optional<Value> evaluateSubgraph(StageState& state, const Frame& frame, const Node& node, std::string_view output, const JsonValue& place);
    [[nodiscard]] std::optional<Value> evaluateKind(StageState& state, const Frame& frame, const Node& node, std::string_view output);
    [[nodiscard]] std::optional<std::string> writeField(StageState& state, const Frame& frame, const JsonValue& link, const Node& node, std::string_view input);
    [[nodiscard]] std::optional<Value> compute(StageState& state, const Node& node, std::vector<Value>& inputs, int size, int line);
    [[nodiscard]] std::optional<Value> writeMarch(StageState& state, const Node& node, const std::string& field, const Value& reach, std::string_view output);
    [[nodiscard]] std::string store(StageState& state, int size, const std::string& expression, int line);
    [[nodiscard]] std::optional<Value> swizzle(const Value& value, const JsonValue& channels, const Node& node, std::string_view input);
    [[nodiscard]] Source assemble(const StageState& vertex, const StageState& fragment, const LibraryReader& readLibrary);
    void addBody(Source& source, const StageState& state, const std::set<std::string>& members, bool properties) const;
    void addLines(Source& source, std::string_view text, int line) const;
    void addHelpers(Source& source, const StageState& state) const;
    [[nodiscard]] std::string declareParameters(const StageState& state, const std::set<std::string>& members, bool properties) const;
    [[nodiscard]] std::string writeVariants(std::string_view code, const LibraryReader& readLibrary);
    [[nodiscard]] static std::optional<std::string> writeGroups(const std::vector<VariantsParser::Group>& groups, const std::vector<std::string_view>& unread);
    void error(const JsonValue& place, std::string message);

    [[nodiscard]] static const Kind* findKind(std::string_view name);
    [[nodiscard]] static const Family* findFamily(std::string_view name);
    [[nodiscard]] static std::optional<int> sizeOf(std::string_view type);
    [[nodiscard]] static std::string contextCode(const Kind& kind, Context context);
    [[nodiscard]] static std::string helperText(std::string_view name);
    [[nodiscard]] static std::string_view describe(Context context);
    [[nodiscard]] static unsigned maskOf(Context context);
    [[nodiscard]] static Value fold(const Kind& kind, const std::vector<Value>& inputs, int size);
    [[nodiscard]] static std::string literal(const Value& value);
    [[nodiscard]] static std::string number(float value);
    [[nodiscard]] static std::string cast(const Value& value, int size);
    [[nodiscard]] static std::string typeName(int size);
};

} // namespace haylen::shaderc
