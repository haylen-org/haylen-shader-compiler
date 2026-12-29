#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <regex>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "JsonParser.hpp"
#include "MaterialGraphWriter.hpp"
#include "SourceFile.hpp"
#include "haylen/shaderc/CompileError.hpp"
#include "haylen/shaderc/PackageReader.hpp"
#include "haylen/shaderc/PackageWriter.hpp"
#include "support/CompilerFixture.hpp"
#include "support/TargetValidator.hpp"

namespace haylen::shaderc::test {

class MaterialGraphTest : public CompilerFixture {
  protected:
    // A graph of every family of nodes: a texture and a normal map, parameters with their descriptions, noise, a fresnel rim and a surface that a wave moves.
    static constexpr std::string_view kGraph = R"({
  "parameters": {
    "tint": {"type": "vec3", "color": true, "group": "Look"},
    "rim": {"type": "float", "range": [0, 8]},
    "heave": {"type": "float", "unit": "m"},
    "albedo": {"type": "texture"},
    "bumps": {"type": "texture"}
  },
  "nodes": {
    "color": {"type": "texture", "texture": "albedo"},
    "tinted": {"type": "multiply", "inputs": {"a": {"node": "color", "channels": "rgb"}, "b": {"parameter": "tint"}}},
    "grain": {"type": "noise", "inputs": {"point": {"node": "position"}}},
    "position": {"type": "worldPosition"},
    "edge": {"type": "fresnel", "inputs": {"power": 3}},
    "glow": {"type": "multiply", "inputs": {"a": {"node": "edge"}, "b": {"parameter": "rim"}}},
    "wave": {"type": "oscillator", "inputs": {"frequency": 0.5, "amplitude": {"parameter": "heave"}}},
    "lift": {"type": "multiply", "inputs": {"a": {"node": "up"}, "b": {"node": "wave"}}},
    "up": {"type": "normal"},
    "surface": {"type": "surface", "inputs": {
      "baseColor": {"node": "tinted"},
      "roughness": {"node": "grain"},
      "normal": {"node": "bumped"},
      "emission": {"node": "glow"},
      "vertexOffset": {"node": "lift"}
    }},
    "bumped": {"type": "normalMap", "texture": "bumps", "inputs": {"strength": 0.5}}
  }
})";

    // Writes the graph as "graph.materialgraph" and returns the surface shader that it reads as.
    static std::string writeSource(std::string_view text) {
        // clang-format off
        const auto readLibrary = [](std::string_view include) {
            return SourceFile::read(std::filesystem::path(HAYLEN_SHADERC_TEST_DATA) / "shaders" / "include" / include);
        };
        // clang-format on
        return MaterialGraphWriter::write(JsonParser::parse(text, "graph.materialgraph"), "graph.materialgraph", readLibrary).text;
    }

    static std::vector<std::string> sourceErrors(std::string_view text) {
        std::vector<std::string> messages;
        try {
            static_cast<void>(writeSource(text));
        } catch (const CompileError& error) {
            for (const Diagnostic& diagnostic : error.getDiagnostics()) {
                messages.push_back(diagnostic.toString());
            }
        }
        return messages;
    }

    // Compiles the graph with the variants of a lit surface with normals, texture coordinates and shadows alone, for SPIR-V.
    Package compileGraph(std::string_view text) const {
        const std::vector<std::string> without = {"gbuffer", "caster", "reveal", "tangent", "color", "mask", "pcss", "moments", "occlusion", "transmission", "motion", "logdepth", "soft", "skin", "morph", "outline", "transmittance", "fragdepth", "additive"};
        return compileFor(text, without, {Package::Target::Spirv});
    }

    Package compileFor(std::string_view text, const std::vector<std::string>& without, const std::vector<Package::Target>& targets) const {
        const std::filesystem::path input = write("graph.materialgraph", text);
        return compiler.compile({.input = input, .includes = {std::filesystem::path(HAYLEN_SHADERC_TEST_DATA) / "shaders" / "include"}, .targets = targets, .without = without});
    }

    // Compiles a graph for every kind of target but the port and checks the SPIR-V of each program, with the variants that skins, morph targets, tangents, colors and the filters of shadows multiply left out.
    void expectCompiles(std::string_view text) const {
        const std::vector<std::string> without = {"skin", "morph", "tangent", "color", "pcss", "moments", "logdepth", "motion", "transmittance", "occlusion"};
        const std::vector<Package::Target> targets = {Package::Target::MslMacos, Package::Target::Hlsl5, Package::Target::Glsl300es, Package::Target::Wgsl, Package::Target::Spirv};
        const Package package = compileFor(text, without, targets);
        ASSERT_FALSE(package.programs.empty());
        for (const Package::Program& program : package.programs) {
            const Package::Code& code = *std::ranges::find(program.targets, Package::Target::Spirv, &Package::Code::target);
            if (code.vertex.source >= 0) {
                EXPECT_EQ(TargetValidator::validateSpirv(package.sources[static_cast<std::size_t>(code.vertex.source)].code.read()), "") << program.name;
            }
            EXPECT_EQ(TargetValidator::validateSpirv(package.sources[static_cast<std::size_t>(code.fragment.source)].code.read()), "") << program.name;
        }
    }
};

TEST_F(MaterialGraphTest, CompilesAGraphOnTheSurfaceContract) {
    const Package package = compileGraph(kGraph);

    EXPECT_EQ(package.name, "graph");
    ASSERT_FALSE(package.programs.empty());
    for (const Package::Program& program : package.programs) {
        EXPECT_EQ(program.program, "surface3d");
        const Package::Code& code = program.targets.front();
        EXPECT_EQ(TargetValidator::validateSpirv(package.sources[static_cast<std::size_t>(code.vertex.source)].code.read()), "") << program.name;
        EXPECT_EQ(TargetValidator::validateSpirv(package.sources[static_cast<std::size_t>(code.fragment.source)].code.read()), "") << program.name;
    }
    const auto tint = std::ranges::find(package.properties, "tint", &Package::Property::name);
    ASSERT_NE(tint, package.properties.end());
    EXPECT_TRUE(tint->color);
    EXPECT_EQ(tint->group, "Look");
}

TEST_F(MaterialGraphTest, SharesTheBlockOfTheMaterialBetweenItsStages) {
    const std::string source = writeSource(kGraph);

    const std::string block = "layout(binding=6) uniform graph_material {\n    float heave;\n    float rim;\n    vec3 tint;\n};\n";
    const std::size_t vertex = source.find(block);
    ASSERT_NE(vertex, std::string::npos);
    EXPECT_NE(source.find(block, vertex + block.size()), std::string::npos);
    EXPECT_NE(source.find("layout(binding=0) uniform texture2D albedo;"), std::string::npos);
    EXPECT_NE(source.find("layout(binding=1) uniform texture2D bumps;"), std::string::npos);
}

TEST_F(MaterialGraphTest, WritesTheSameSourceForAnyOrderOfTheNodesWithoutTheNodesThatReachNoOutput) {
    const std::string first = R"({"nodes": {
  "a": {"type": "uv"},
  "b": {"type": "multiply", "inputs": {"a": {"node": "a"}, "b": 2}},
  "c": {"type": "multiply", "inputs": {"a": {"node": "a"}, "b": 2}},
  "unused": {"type": "sin", "inputs": {"x": {"node": "a"}}},
  "out": {"type": "surface", "inputs": {"baseColor": {"node": "sum"}}},
  "sum": {"type": "vec3", "inputs": {"x": {"node": "b", "channels": "x"}, "y": {"node": "c", "channels": "y"}}}
}})";
    const std::string second = R"({"nodes": {
  "out": {"type": "surface", "inputs": {"baseColor": {"node": "sum"}}},
  "sum": {"type": "vec3", "inputs": {"x": {"node": "b", "channels": "x"}, "y": {"node": "c", "channels": "y"}}},
  "c": {"type": "multiply", "inputs": {"a": {"node": "a"}, "b": 2}},
  "b": {"type": "multiply", "inputs": {"a": {"node": "a"}, "b": 2}},
  "a": {"type": "uv"}
}})";

    const std::string source = writeSource(first);
    EXPECT_EQ(source, writeSource(second));
    EXPECT_NE(source.find("    vec2 g0 = f.uv * vec2(2.0);\n    vec3 g1 = vec3(g0.x, g0.y, 0.0);\n    s.base_color = g1;\n"), std::string::npos) << source;
    EXPECT_EQ(source.find("sin("), std::string::npos);
}

TEST_F(MaterialGraphTest, FoldsConstantNodesToTheirValueWithinTheEpsilonOfFloats) {
    const std::string source = writeSource(R"({"nodes": {
  "angle": {"type": "sin", "inputs": {"x": 0.7}},
  "scaled": {"type": "multiply", "inputs": {"a": {"node": "angle"}, "b": [0.2, 0.4, 0.6]}},
  "lifted": {"type": "smoothstep", "inputs": {"edge0": 0, "edge1": 1, "x": {"node": "scaled"}}},
  "out": {"type": "surface", "inputs": {"baseColor": {"node": "lifted"}}}
}})");

    const std::regex assignment(R"(s\.base_color = vec3\(([^,]+), ([^,]+), ([^)]+)\);)");
    std::smatch match;
    ASSERT_TRUE(std::regex_search(source, match, assignment)) << source;
    for (std::size_t component = 0; component < 3; ++component) {
        const double x = std::sin(0.7) * 0.2 * static_cast<double>(component + 1);
        const double expected = x * x * (3.0 - 2.0 * x);
        EXPECT_NEAR(std::stod(match[component + 1].str()), expected, 1e-6);
    }
}

TEST_F(MaterialGraphTest, CompilesOnlyTheAttributesOfTheMeshThatItsCodeReads) {
    struct Case {
        std::string_view graph;
        std::vector<std::string_view> read;
        std::vector<std::string_view> unread;
    };
    // The frame of the tangents falls back to the texture coordinates of the mesh, so a normal map with coordinates of its own reads both.
    // clang-format off
    const std::vector<Case> cases = {
        {R"({"nodes": {"out": {"type": "surface", "inputs": {"baseColor": 0.5}}}})", {"normal"}, {"uv", "tangent", "color"}},
        {R"({"parameters": {"bumps": {"type": "texture"}}, "nodes": {
            "place": {"type": "worldPosition"},
            "bumped": {"type": "normalMap", "texture": "bumps", "inputs": {"uv": {"node": "place", "channels": "xz"}}},
            "out": {"type": "surface", "inputs": {"normal": {"node": "bumped"}}}}})", {"uv", "tangent"}, {"color"}},
        {R"({"functions": {"paint": {"returns": "vec3", "code": ["#ifdef HAYLEN_COLOR", "return haylen_color.rgb;", "#else", "return vec3(1.0);", "#endif"]}}, "nodes": {
            "painted": {"type": "paint"},
            "out": {"type": "surface", "inputs": {"baseColor": {"node": "painted"}}}}})", {"color"}, {"uv", "tangent"}},
    };
    // clang-format on
    for (const Case& graph : cases) {
        const std::string source = writeSource(graph.graph);
        ASSERT_NE(source.find("@variants surface3d"), std::string::npos) << source;
        const std::string variants = source.substr(source.find("@variants surface3d"));
        for (const std::string_view feature : graph.read) {
            EXPECT_TRUE(std::regex_search(variants, std::regex(std::format("\\b{}\\b", feature)))) << feature << '\n' << source;
        }
        for (const std::string_view feature : graph.unread) {
            EXPECT_FALSE(std::regex_search(variants, std::regex(std::format("\\b{}\\b", feature)))) << feature << '\n' << source;
        }
    }
}

// The bits tell the attribute that the graph reads, whose variants stay out here, from the ones it never reads.
TEST_F(MaterialGraphTest, KeepsTheFeaturesThatTheGraphNamesAndTakesInItsPackage) {
    const std::string nodes = R"("nodes": {"paint": {"type": "vertexColor"}, "out": {"type": "unlit", "inputs": {"color": {"node": "paint", "channels": "rgb"}}}})";
    const Package named = PackageReader::read(PackageWriter::write(compileGraph(std::format(R"({{"features": ["shadows", "skinning"], {}}})", nodes))));
    const Package plain = PackageReader::read(PackageWriter::write(compileGraph(std::format("{{{}}}", nodes))));

    EXPECT_EQ(named.graphFeatures, (std::vector<std::string>{"shadows", "skinning"}));
    EXPECT_EQ(plain.graphFeatures, std::nullopt);
    for (std::size_t feature = 0; feature < plain.features.size(); ++feature) {
        const std::string& name = plain.features[feature].name;
        const bool taken = (plain.taken & (std::uint64_t{1} << feature)) != 0;
        EXPECT_TRUE(name != "color" || taken);
        EXPECT_TRUE((name != "uv" && name != "tangent") || !taken) << name;
    }
    EXPECT_EQ(sourceErrors(std::format(R"({{"features": "shadows", {}}})", nodes)).size(), 1U);
}

TEST_F(MaterialGraphTest, NamesTheNodesOfACycle) {
    const std::vector<std::string> errors = sourceErrors(R"({"nodes": {
  "a": {"type": "sin", "inputs": {"x": {"node": "b"}}},
  "b": {"type": "cos", "inputs": {"x": {"node": "a"}}},
  "out": {"type": "surface", "inputs": {"alpha": {"node": "a"}}}
}})");

    EXPECT_EQ(errors, (std::vector<std::string>{"graph.materialgraph:2:8: error: The nodes \"a\" and \"b\" form a cycle, so none of them has a value. Remove one of their links."}));
}

TEST_F(MaterialGraphTest, NamesTheNodeOfAValueOfTheWrongSize) {
    const std::vector<std::string> errors = sourceErrors(R"({"nodes": {
  "uv": {"type": "uv"},
  "out": {"type": "surface", "inputs": {"emission": {"node": "uv"}}}
}})");

    EXPECT_EQ(errors, (std::vector<std::string>{"graph.materialgraph:3:53: error: The input \"emission\" of the node \"out\" takes a vec3, while its value is a vec2."}));
}

TEST_F(MaterialGraphTest, RefusesANodeOfTheFragmentStageInTheVertexStage) {
    const std::vector<std::string> errors = sourceErrors(R"({"nodes": {
  "rim": {"type": "fresnel"},
  "out": {"type": "surface", "inputs": {"vertexOffset": {"node": "rim"}}}
}})");

    EXPECT_EQ(errors, (std::vector<std::string>{"graph.materialgraph:2:10: error: The node \"rim\" of the type \"fresnel\" cannot run in the vertex stage, where the \"vertexOffset\" of the output runs."}));
}

TEST_F(MaterialGraphTest, ReportsThePlaceOfAMistakeOfTheJson) {
    const std::vector<std::string> errors = sourceErrors("{\"nodes\": {\n  \"a\": {\"type\": \"uv\",}\n}}");

    EXPECT_EQ(errors, (std::vector<std::string>{"graph.materialgraph:2:22: error: A key in double quotes is expected."}));
}

TEST_F(MaterialGraphTest, CompilesASurfaceOfTheNodesOfTexturesNoiseAndBlends) {
    // clang-format off
    expectCompiles(R"({
  "parameters": {"albedo": {"type": "texture"}, "heights": {"type": "texture"}, "rock": {"type": "texture"}, "sheet": {"type": "texture"}, "fade": {"type": "float", "unit": "m"}},
  "nodes": {
    "relief": {"type": "parallax", "texture": "heights", "inputs": {"depth": 0.08}},
    "ground": {"type": "stochasticTiling", "texture": "albedo", "inputs": {"uv": {"node": "relief"}}},
    "cliff": {"type": "triplanar", "texture": "rock", "inputs": {"scale": 0.5}},
    "clock": {"type": "time"},
    "frame": {"type": "spriteFrame", "inputs": {"columns": 4, "rows": 4, "frame": {"node": "clock"}}},
    "flame": {"type": "texture", "texture": "sheet", "inputs": {"uv": {"node": "frame"}}},
    "cells": {"type": "voronoi"},
    "up": {"type": "normal"},
    "blend": {"type": "heightBlend", "inputs": {"a": {"node": "ground", "channels": "rgb"}, "b": {"node": "cliff", "channels": "rgb"}, "heightA": {"node": "cells", "channels": "x"}, "heightB": {"node": "cells", "channels": "y"}, "t": {"node": "up", "channels": "y"}}},
    "edge": {"type": "depthFade", "inputs": {"distance": {"parameter": "fade"}}},
    "glow": {"type": "multiply", "inputs": {"a": {"node": "flame", "channels": "rgb"}, "b": {"node": "edge"}}},
    "swirl": {"type": "curlNoise"},
    "lift": {"type": "multiply", "inputs": {"a": {"node": "swirl"}, "b": 0.01}},
    "out": {"type": "surface", "inputs": {"baseColor": {"node": "blend"}, "emission": {"node": "glow"}, "vertexOffset": {"node": "lift"}}}
  }
})");
    // clang-format on
}

TEST_F(MaterialGraphTest, CompilesEveryOutputOnTheContractOfItsLibrary) {
    // clang-format off
    const std::vector<std::string_view> graphs = {
        R"({"nodes": {"out": {"type": "toon", "inputs": {"baseColor": [0.8, 0.3, 0.2], "bands": 4, "softness": 0.02}}}})",
        R"({"nodes": {"along": {"type": "vec3", "inputs": {"y": 1}}, "out": {"type": "hair", "inputs": {"baseColor": [0.3, 0.2, 0.1], "direction": {"node": "along"}, "shift": 0.15, "roughness": 0.35}}}})",
        R"({"nodes": {"rim": {"type": "fresnel"}, "out": {"type": "unlit", "inputs": {"color": {"node": "rim"}}}}})",
        R"({"nodes": {"fade": {"type": "depthFade"}, "out": {"type": "particle", "inputs": {"baseColor": [1, 0.5, 0.1], "alpha": {"node": "fade"}, "additive": 1}}}})",
        R"({"parameters": {"panorama": {"type": "texture"}}, "nodes": {"stars": {"type": "equirectangular", "texture": "panorama"}, "out": {"type": "sky", "inputs": {"color": {"node": "stars", "channels": "rgb"}}}}})",
        R"({"parameters": {"thickness": {"type": "float"}}, "nodes": {"wisps": {"type": "noise"}, "dense": {"type": "multiply", "inputs": {"a": {"node": "wisps"}, "b": {"parameter": "thickness"}}}, "out": {"type": "fog", "steps": 24, "inputs": {"color": [0.7, 0.75, 0.8], "density": {"node": "dense"}}}}})",
        R"({"parameters": {"amount": {"type": "float"}, "grain": {"type": "texture"}}, "nodes": {
            "scene": {"type": "sceneColor"}, "soft": {"type": "blur", "inputs": {"radius": 2}}, "far": {"type": "sceneDepth"}, "up": {"type": "sceneNormal"}, "noise": {"type": "stochasticTiling", "texture": "grain"},
            "scaled": {"type": "multiply", "inputs": {"a": {"node": "far"}, "b": {"parameter": "amount"}}}, "share": {"type": "saturate", "inputs": {"x": {"node": "scaled"}}},
            "mixed": {"type": "mix", "inputs": {"a": {"node": "scene"}, "b": {"node": "soft"}, "t": {"node": "share"}}}, "lift": {"type": "multiply", "inputs": {"a": {"node": "noise"}, "b": {"node": "up", "channels": "y"}}},
            "tinted": {"type": "add", "inputs": {"a": {"node": "mixed"}, "b": {"node": "lift"}}}, "out": {"type": "post", "inputs": {"color": {"node": "tinted"}}}}})",
    };
    // clang-format on

    for (const std::string_view graph : graphs) {
        SCOPED_TRACE(graph);
        expectCompiles(graph);
    }
}

TEST_F(MaterialGraphTest, MarchesAFieldOfASubgraphAndAFunctionAndWritesTheDepthOfThePoint) {
    // clang-format off
    const std::string_view graph = R"({
  "functions": {"rounded": {"inputs": {"point": "vec3", "size": "vec3"}, "returns": "float", "code": ["vec3 q = abs(point) - size;", "return length(max(q, 0.0)) + min(max(q.x, max(q.y, q.z)), 0.0) - 0.05;"]}},
  "subgraphs": {"shape": {"inputs": {"point": "vec3"}, "outputs": {"distance": "float"}, "nodes": {
    "p": {"type": "input", "name": "point"},
    "box": {"type": "rounded", "inputs": {"point": {"node": "p"}, "size": [0.3, 0.3, 0.3]}},
    "r": {"type": "return", "inputs": {"distance": {"node": "box"}}}
  }}},
  "nodes": {
    "here": {"type": "worldPosition"},
    "field": {"type": "shape", "inputs": {"point": {"node": "here"}}},
    "march": {"type": "rayMarch", "steps": 48, "inputs": {"distance": {"node": "field"}, "maxDistance": 10}},
    "out": {"type": "surface", "inputs": {"position": {"node": "march", "output": "position"}, "normal": {"node": "march", "output": "normal"}, "baseColor": [0.2, 0.6, 0.9]}}
  }
})";
    // clang-format on

    const std::string source = writeSource(graph);
    EXPECT_NE(source.find("float graph_field_0(HaylenFragment f, vec3 point) {\n    float g0 = graph_function_rounded(point, vec3(0.3, 0.3, 0.3));\n    return g0;\n}"), std::string::npos) << source;
    EXPECT_NE(source.find("@variants surface3d (fragdepth) (lit)"), std::string::npos);
    expectCompiles(graph);
}

TEST_F(MaterialGraphTest, WritesEachCallOfASubgraphWithItsOwnInputs) {
    const std::string source = writeSource(R"({
  "subgraphs": {"double": {"inputs": {"x": "float"}, "outputs": {"y": "float"}, "nodes": {
    "in": {"type": "input", "name": "x"},
    "twice": {"type": "multiply", "inputs": {"a": {"node": "in"}, "b": 2}},
    "back": {"type": "return", "inputs": {"y": {"node": "twice"}}}
  }}},
  "nodes": {
    "uv": {"type": "uv"},
    "a": {"type": "double", "inputs": {"x": {"node": "uv", "channels": "x"}}},
    "b": {"type": "double", "inputs": {"x": {"node": "uv", "channels": "y"}}},
    "c": {"type": "double", "inputs": {"x": {"node": "uv", "channels": "x"}}},
    "out": {"type": "surface", "inputs": {"baseColor": {"node": "color"}}},
    "color": {"type": "vec3", "inputs": {"x": {"node": "a"}, "y": {"node": "b"}, "z": {"node": "c"}}}
  }
})");

    EXPECT_NE(source.find("    float g0 = f.uv.x * 2.0;\n    float g1 = f.uv.y * 2.0;\n    vec3 g2 = vec3(g0, g1, g0);\n"), std::string::npos) << source;
}

TEST_F(MaterialGraphTest, NamesTheLineOfTheGraphOfAMistakeInTheCodeOfAFunction) {
    // clang-format off
    const std::string_view graph = R"({"functions": {"blend": {"inputs": {"a": "float"}, "returns": "float", "code": [
  "float twice = a * 2.0;",
  "return twice + missing;"
]}},
"nodes": {"uv": {"type": "uv"}, "b": {"type": "blend", "inputs": {"a": {"node": "uv", "channels": "x"}}}, "out": {"type": "surface", "inputs": {"alpha": {"node": "b"}}}}})";
    // clang-format on

    try {
        static_cast<void>(compileGraph(graph));
        FAIL() << "The graph compiled.";
    } catch (const CompileError& error) {
        const std::vector<Diagnostic>& diagnostics = error.getDiagnostics();
        const bool named = std::ranges::any_of(diagnostics, [](const Diagnostic& diagnostic) { return diagnostic.file.ends_with("graph.materialgraph") && diagnostic.line == 3 && diagnostic.message.find("missing") != std::string::npos; });
        EXPECT_TRUE(named) << diagnostics.front().toString();
    }
}

TEST_F(MaterialGraphTest, AsksForTheOutputOfANodeOfSeveralAndRefusesASubgraphThatCallsItself) {
    const std::vector<std::string> march = sourceErrors(R"({"nodes": {
  "field": {"type": "length", "inputs": {"x": {"node": "here"}}},
  "here": {"type": "worldPosition"},
  "march": {"type": "rayMarch", "inputs": {"distance": {"node": "field"}}},
  "out": {"type": "surface", "inputs": {"position": {"node": "march"}}}
}})");
    const std::vector<std::string> loop = sourceErrors(R"({"subgraphs": {"loop": {"outputs": {"y": "float"}, "nodes": {
  "again": {"type": "loop"},
  "back": {"type": "return", "inputs": {"y": {"node": "again"}}}
}}},
"nodes": {"first": {"type": "loop"}, "out": {"type": "surface", "inputs": {"alpha": {"node": "first"}}}}})");

    EXPECT_EQ(march, (std::vector<std::string>{"graph.materialgraph:5:53: error: The link to the node \"march\" needs the \"output\" it reads, one of the outputs of the node."}));
    EXPECT_EQ(loop, (std::vector<std::string>{"graph.materialgraph:3:46: error: The subgraph \"loop\" calls itself through the node \"again\", so it never ends."}));
}

} // namespace haylen::shaderc::test
