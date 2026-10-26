#include "MaterialGraphWriter.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>
#include <utility>

#include "Names.hpp"
#include "haylen/shaderc/CompileError.hpp"

namespace haylen::shaderc {

// clang-format off
const std::vector<MaterialGraphWriter::Kind> MaterialGraphWriter::kKinds = {
    {.name = "uv", .size = 2, .code = "$.uv"},
    {.name = "worldPosition", .size = 3, .code = "POINT", .contexts = kWorld},
    {.name = "normal", .size = 3, .code = "NORMAL", .contexts = kWorld},
    {.name = "vertexColor", .size = 4, .code = "$.color", .contexts = kWorld},
    {.name = "time", .size = 1, .code = "$.time", .contexts = kWorld},
    {.name = "viewDirection", .size = 3, .code = "f.view_direction", .contexts = kPixel},
    {.name = "viewDepth", .size = 1, .code = "f.view_depth", .contexts = kPixel},
    {.name = "skyDirection", .size = 3, .code = "-f.view_direction", .contexts = kPixel},
    {.name = "postColor", .size = 4, .code = "p.color", .contexts = kPost},
    {.name = "add", .inputs = {Input::generic("a"), Input::generic("b")}, .code = "{0} + {1}", .fold = Fold::Componentwise, .component = [](float a, float b, float) { return a + b; }},
    {.name = "subtract", .inputs = {Input::generic("a"), Input::generic("b")}, .code = "{0} - {1}", .fold = Fold::Componentwise, .component = [](float a, float b, float) { return a - b; }},
    {.name = "multiply", .inputs = {Input::generic("a"), Input::generic("b")}, .code = "{0} * {1}", .fold = Fold::Componentwise, .component = [](float a, float b, float) { return a * b; }},
    {.name = "divide", .inputs = {Input::generic("a"), Input::generic("b")}, .code = "{0} / {1}", .fold = Fold::Componentwise, .component = [](float a, float b, float) { return a / b; }},
    {.name = "minimum", .inputs = {Input::generic("a"), Input::generic("b")}, .code = "min({0}, {1})", .fold = Fold::Componentwise, .component = [](float a, float b, float) { return std::min(a, b); }},
    {.name = "maximum", .inputs = {Input::generic("a"), Input::generic("b")}, .code = "max({0}, {1})", .fold = Fold::Componentwise, .component = [](float a, float b, float) { return std::max(a, b); }},
    {.name = "power", .inputs = {Input::generic("base"), Input::generic("exponent")}, .code = "pow({0}, {1})", .fold = Fold::Componentwise, .component = [](float a, float b, float) { return std::pow(a, b); }},
    {.name = "modulo", .inputs = {Input::generic("a"), Input::generic("b")}, .code = "mod({0}, {1})", .fold = Fold::Componentwise, .component = [](float a, float b, float) { return a - b * std::floor(a / b); }},
    {.name = "step", .inputs = {Input::generic("edge"), Input::generic("x")}, .code = "step({0}, {1})", .fold = Fold::Componentwise, .component = [](float edge, float x, float) { return x < edge ? 0.0F : 1.0F; }},
    {.name = "abs", .inputs = {Input::generic("x")}, .code = "abs({0})", .fold = Fold::Componentwise, .component = [](float x, float, float) { return std::abs(x); }},
    {.name = "floor", .inputs = {Input::generic("x")}, .code = "floor({0})", .fold = Fold::Componentwise, .component = [](float x, float, float) { return std::floor(x); }},
    {.name = "ceil", .inputs = {Input::generic("x")}, .code = "ceil({0})", .fold = Fold::Componentwise, .component = [](float x, float, float) { return std::ceil(x); }},
    {.name = "fract", .inputs = {Input::generic("x")}, .code = "fract({0})", .fold = Fold::Componentwise, .component = [](float x, float, float) { return x - std::floor(x); }},
    {.name = "sin", .inputs = {Input::generic("x")}, .code = "sin({0})", .fold = Fold::Componentwise, .component = [](float x, float, float) { return std::sin(x); }},
    {.name = "cos", .inputs = {Input::generic("x")}, .code = "cos({0})", .fold = Fold::Componentwise, .component = [](float x, float, float) { return std::cos(x); }},
    {.name = "sqrt", .inputs = {Input::generic("x")}, .code = "sqrt({0})", .fold = Fold::Componentwise, .component = [](float x, float, float) { return std::sqrt(x); }},
    {.name = "exp", .inputs = {Input::generic("x")}, .code = "exp({0})", .fold = Fold::Componentwise, .component = [](float x, float, float) { return std::exp(x); }},
    {.name = "negate", .inputs = {Input::generic("x")}, .code = "-{0}", .fold = Fold::Componentwise, .component = [](float x, float, float) { return -x; }},
    {.name = "oneMinus", .inputs = {Input::generic("x")}, .code = "1.0 - {0}", .fold = Fold::Componentwise, .component = [](float x, float, float) { return 1.0F - x; }},
    {.name = "saturate", .inputs = {Input::generic("x")}, .code = "clamp({0}, 0.0, 1.0)", .fold = Fold::Componentwise, .component = [](float x, float, float) { return std::clamp(x, 0.0F, 1.0F); }},
    {.name = "mix", .inputs = {Input::generic("a"), Input::generic("b"), Input::generic("t")}, .code = "mix({0}, {1}, {2})", .fold = Fold::Componentwise, .component = [](float a, float b, float t) { return a * (1.0F - t) + b * t; }},
    {.name = "clamp", .inputs = {Input::generic("x"), Input::generic("minimum", 0.0F), Input::generic("maximum", 1.0F)}, .code = "clamp({0}, {1}, {2})", .fold = Fold::Componentwise, .component = [](float x, float low, float high) { return std::min(std::max(x, low), high); }},
    {.name = "smoothstep", .inputs = {Input::generic("edge0"), Input::generic("edge1"), Input::generic("x")}, .code = "smoothstep({0}, {1}, {2})", .fold = Fold::Componentwise, .component = [](float low, float high, float x) { const float t = std::clamp((x - low) / (high - low), 0.0F, 1.0F); return t * t * (3.0F - 2.0F * t); }},
    {.name = "dot", .inputs = {Input::generic("a"), Input::generic("b")}, .size = 1, .code = "dot({0}, {1})", .fold = Fold::Dot},
    {.name = "length", .inputs = {Input::generic("x")}, .size = 1, .code = "length({0})", .fold = Fold::Length},
    {.name = "distance", .inputs = {Input::generic("a"), Input::generic("b")}, .size = 1, .code = "distance({0}, {1})", .fold = Fold::Distance},
    {.name = "normalize", .inputs = {Input::generic("x")}, .code = "normalize({0})", .fold = Fold::Normalize},
    {.name = "cross", .inputs = {Input::sized("a", 3), Input::sized("b", 3)}, .size = 3, .code = "cross({0}, {1})", .fold = Fold::Cross},
    {.name = "vec2", .inputs = {Input::sized("x", 1, 0.0F), Input::sized("y", 1, 0.0F)}, .size = 2, .code = "vec2({0}, {1})", .fold = Fold::Combine},
    {.name = "vec3", .inputs = {Input::sized("x", 1, 0.0F), Input::sized("y", 1, 0.0F), Input::sized("z", 1, 0.0F)}, .size = 3, .code = "vec3({0}, {1}, {2})", .fold = Fold::Combine},
    {.name = "vec4", .inputs = {Input::sized("x", 1, 0.0F), Input::sized("y", 1, 0.0F), Input::sized("z", 1, 0.0F), Input::sized("w", 1, 0.0F)}, .size = 4, .code = "vec4({0}, {1}, {2}, {3})", .fold = Fold::Combine},
    {.name = "texture", .inputs = {Input::linked("uv", 2, "uv")}, .size = 4, .code = "graph_{1}_textureLOD({0})", .helpers = {"graph_@_textureLOD"}, .texture = true},
    {.name = "normalMap", .inputs = {Input::linked("uv", 2, "uv"), Input::sized("strength", 1, 1.0F)}, .size = 3, .code = "graph_normal_map(f, graph_{2}_texture({0}).xyz, {1})", .contexts = kFragment, .helpers = {"graph_normal_map", "graph_@_texture"}, .texture = true},
    {.name = "fresnel", .inputs = {Input::sized("power", 1, 5.0F)}, .size = 1, .code = "pow(1.0 - clamp(dot(f.face_normal, f.view_direction), 0.0, 1.0), {0})", .contexts = kPixel},
    {.name = "noise", .inputs = {Input::linked("point", 3, "worldPosition")}, .size = 1, .code = "graph_noise({0})", .helpers = {"graph_noise"}},
    {.name = "checker", .inputs = {Input::linked("uv", 2, "uv"), Input::sized("scale", 1, 1.0F)}, .size = 1, .code = "graph_checker({0} * {1})", .helpers = {"graph_checker"}},
    {.name = "rotateUv", .inputs = {Input::linked("uv", 2, "uv"), Input::sized("angle", 1, 0.0F), Input::sized("center", 2, 0.5F)}, .size = 2, .code = "graph_rotate({0}, {1}, {2})", .helpers = {"graph_rotate"}},
    {.name = "oscillator", .inputs = {Input::sized("frequency", 1, 1.0F), Input::sized("amplitude", 1, 1.0F), Input::sized("phase", 1, 0.0F)}, .size = 1, .code = "sin(({2} + $.time * {0}) * 6.28318530718) * {1}", .contexts = kWorld},
    {.name = "triplanar", .inputs = {Input::linked("point", 3, "worldPosition"), Input::linked("normal", 3, "normal"), Input::sized("scale", 1, 1.0F), Input::sized("sharpness", 1, 4.0F)}, .size = 4, .code = "graph_{4}_triplanarLOD({0}, {1}, {2}, {3})", .contexts = kWorld, .helpers = {"graph_@_triplanarLOD"}, .texture = true},
    {.name = "parallax", .inputs = {Input::linked("uv", 2, "uv"), Input::sized("depth", 1, 0.05F)}, .size = 2, .code = "graph_{2}_parallax(f, {0}, {1})", .contexts = kFragment, .helpers = {"graph_@_parallax"}, .texture = true},
    {.name = "matcap", .inputs = {Input::linked("normal", 3, "normal")}, .size = 4, .code = "graph_{1}_texture(graph_matcap_uv({0}, f.view_direction))", .contexts = kFragment, .helpers = {"graph_matcap_uv", "graph_@_texture"}, .texture = true},
    {.name = "equirectangular", .inputs = {Input::linked("direction", 3, "skyDirection")}, .size = 4, .code = "graph_{1}_textureLOD(graph_equirectangular({0}))", .contexts = kPixel, .helpers = {"graph_equirectangular", "graph_@_textureLOD"}, .texture = true},
    {.name = "spriteFrame", .inputs = {Input::linked("uv", 2, "uv"), Input::sized("columns", 1, 1.0F), Input::sized("rows", 1, 1.0F), Input::sized("frame", 1, 0.0F)}, .size = 2, .code = "graph_sprite_frame({0}, {1}, {2}, {3})", .helpers = {"graph_sprite_frame"}},
    {.name = "voronoi", .inputs = {Input::linked("point", 3, "worldPosition")}, .size = 3, .code = "graph_voronoi({0})", .helpers = {"graph_voronoi"}},
    {.name = "curlNoise", .inputs = {Input::linked("point", 3, "worldPosition")}, .size = 3, .code = "graph_curl({0})", .helpers = {"graph_curl"}},
    {.name = "blur", .inputs = {Input::linked("uv", 2, "uv"), Input::sized("radius", 1, 1.0F)}, .size = 4, .code = "graph_{2}_blurLOD({0}, {1})", .post = "graph_blur_image({0}, {1})", .helpers = {"graph_@_blurLOD"}, .texture = true, .image = true},
    {.name = "heightBlend", .inputs = {Input::generic("a"), Input::generic("b"), Input::sized("heightA", 1), Input::sized("heightB", 1), Input::sized("t", 1, 0.5F), Input::sized("contrast", 1, 0.1F)}, .code = "mix({0}, {1}, graph_height_share({2}, {3}, {4}, {5}))", .helpers = {"graph_height_share"}},
    {.name = "stochasticTiling", .inputs = {Input::linked("uv", 2, "uv")}, .size = 4, .code = "graph_{1}_stochastic({0})", .contexts = kFragment | kPost, .helpers = {"graph_hash3", "graph_@_stochastic"}, .texture = true},
    {.name = "depthFade", .inputs = {Input::sized("distance", 1, 1.0F)}, .size = 1, .code = "graph_depth_fade(f, {0})", .contexts = kFragment, .helpers = {"graph_depth_fade"}},
    {.name = "sceneDepth", .inputs = {Input::linked("uv", 2, "uv")}, .size = 1, .code = "graph_scene_depth()", .contexts = kFragment | kPost, .post = "haylen_post_distance({0})", .helpers = {"graph_scene_depth"}},
    {.name = "sceneColor", .inputs = {Input::linked("uv", 2, "uv")}, .size = 4, .code = "haylen_post_read({0})", .contexts = kPost},
    {.name = "sceneNormal", .inputs = {Input::linked("uv", 2, "uv")}, .size = 3, .code = "haylen_post_normal({0})", .contexts = kPost},
    {.name = "rayMarch", .inputs = {Input::sampled("distance"), Input::sized("maxDistance", 1, 100.0F)}, .size = 3, .contexts = kFragment, .outputs = {"position", "normal"}},
};

const std::vector<MaterialGraphWriter::Family> MaterialGraphWriter::kFamilies = {
    {.name = "surface", .include = "haylen/3d/surface3d.glsl", .fields = {
        {.name = "vertexOffset", .size = 3, .statement = "v.world_position += {};", .context = Context::Vertex},
        {.name = "baseColor", .size = 3, .statement = "s.base_color = {};"}, {.name = "alpha", .size = 1, .statement = "s.alpha = {};"},
        {.name = "metallic", .size = 1, .statement = "s.metallic = {};"}, {.name = "roughness", .size = 1, .statement = "s.roughness = {};"},
        {.name = "normal", .size = 3, .statement = "s.normal = {};"}, {.name = "occlusion", .size = 1, .statement = "s.occlusion = {};"},
        {.name = "emission", .size = 3, .statement = "s.emission = {};"}, {.name = "transmission", .size = 1, .statement = "s.transmission = {};"},
        {.name = "ior", .size = 1, .statement = "s.ior = {};"}, {.name = "additive", .size = 1, .statement = "s.additive = {};"},
        {.name = "position", .size = 3, .statement = "s.position = {};"}}},
    {.name = "unlit", .include = "haylen/3d/surface3d.glsl", .fields = {
        {.name = "vertexOffset", .size = 3, .statement = "v.world_position += {};", .context = Context::Vertex},
        {.name = "color", .size = 3, .statement = "s.base_color = {};"}, {.name = "alpha", .size = 1, .statement = "s.alpha = {};"},
        {.name = "additive", .size = 1, .statement = "s.additive = {};"}}, .variants = Variants::Unlit},
    {.name = "toon", .include = "haylen/3d/surface3d.glsl", .fields = {
        {.name = "vertexOffset", .size = 3, .statement = "v.world_position += {};", .context = Context::Vertex},
        {.name = "baseColor", .size = 3, .statement = "s.base_color = {};"}, {.name = "alpha", .size = 1, .statement = "s.alpha = {};"},
        {.name = "roughness", .size = 1, .statement = "s.roughness = {};"}, {.name = "normal", .size = 3, .statement = "s.normal = {};"},
        {.name = "occlusion", .size = 1, .statement = "s.occlusion = {};"}, {.name = "emission", .size = 3, .statement = "s.emission = {};"},
        {.name = "bands", .size = 1, .statement = "s.toon_bands = {};"}, {.name = "softness", .size = 1, .statement = "s.toon_softness = {};"}},
        .fragmentStart = "s.shading = kHaylenShadingToon;", .variants = Variants::Layered},
    {.name = "hair", .include = "haylen/3d/surface3d.glsl", .fields = {
        {.name = "vertexOffset", .size = 3, .statement = "v.world_position += {};", .context = Context::Vertex},
        {.name = "baseColor", .size = 3, .statement = "s.base_color = {};"}, {.name = "alpha", .size = 1, .statement = "s.alpha = {};"},
        {.name = "roughness", .size = 1, .statement = "s.roughness = {};"}, {.name = "normal", .size = 3, .statement = "s.normal = {};"},
        {.name = "occlusion", .size = 1, .statement = "s.occlusion = {};"}, {.name = "emission", .size = 3, .statement = "s.emission = {};"},
        {.name = "direction", .size = 3, .statement = "s.anisotropy_direction = {};"}, {.name = "shift", .size = 1, .statement = "s.hair_shift = {};"}},
        .fragmentStart = "s.shading = kHaylenShadingHair;\ns.anisotropy_direction = f.world_tangent.xyz;", .variants = Variants::Layered},
    {.name = "particle", .include = "haylen/3d/particles3d.glsl", .fields = {
        {.name = "vertexOffset", .size = 3, .statement = "v.world_position += {};", .context = Context::Vertex},
        {.name = "baseColor", .size = 3, .statement = "s.base_color = {};"}, {.name = "alpha", .size = 1, .statement = "s.alpha = {};"},
        {.name = "emission", .size = 3, .statement = "s.emission = {};"}, {.name = "additive", .size = 1, .statement = "s.additive = {};"}},
        .vertexStart = "haylen_particle_billboard(v);", .fragmentStart = "s.roughness = 1.0;", .vertexBlock = "haylen_particle3d_vertex", .variants = Variants::Library},
    {.name = "sky", .include = "haylen/3d/skydome3d.glsl", .fields = {{.name = "color", .size = 3, .statement = "s.base_color = {};"}},
        .vertexStart = "haylen_skydome(v);", .vertexBlock = "haylen_skydome3d_vertex", .variants = Variants::Library},
    {.name = "fog", .include = "haylen/3d/fog3d.glsl", .fields = {{.name = "color", .size = 3, .statement = "s.base_color = {};"}, {.name = "density", .size = 1, .field = true}},
        .vertexStart = "haylen_fog_volume(v);", .vertexBlock = "haylen_fog3d_vertex", .fragmentBlock = "haylen_fog3d_fragment", .variants = Variants::Library},
    {.name = "post", .include = "haylen/3d/post3d.glsl", .fields = {{.name = "color", .size = 4, .statement = "return {};", .context = Context::Post}}, .variants = Variants::Library, .post = true},
};
// clang-format on

const std::vector<MaterialGraphWriter::Helper> MaterialGraphWriter::kHelpers = {
    {.name = "graph_hash", .text = "float graph_hash(vec3 point) {\n    vec3 cell = fract(point * 0.3183099 + 0.1) * 17.0;\n    return fract(cell.x * cell.y * cell.z * (cell.x + cell.y + cell.z));\n}\n"},
    {.name = "graph_hash3", .text = "vec3 graph_hash3(vec3 point) {\n    vec3 cell = vec3(dot(point, vec3(127.1, 311.7, 74.7)), dot(point, vec3(269.5, 183.3, 246.1)), dot(point, vec3(113.5, 271.9, 124.6)));\n    return fract(sin(cell) * 43758.5453);\n}\n"},
    {.name = "graph_noise",
     .needs = {"graph_hash"},
     .text = "// Value noise from 0 to 1 that changes smoothly over one unit.\nfloat graph_noise(vec3 point) {\n    vec3 cell = floor(point);\n    vec3 inner = fract(point);\n    vec3 t = inner * inner * (3.0 - 2.0 * inner);\n"
             "    float bottom = mix(mix(graph_hash(cell), graph_hash(cell + vec3(1.0, 0.0, 0.0)), t.x), mix(graph_hash(cell + vec3(0.0, 1.0, 0.0)), graph_hash(cell + vec3(1.0, 1.0, 0.0)), t.x), t.y);\n"
             "    float top = mix(mix(graph_hash(cell + vec3(0.0, 0.0, 1.0)), graph_hash(cell + vec3(1.0, 0.0, 1.0)), t.x), mix(graph_hash(cell + vec3(0.0, 1.0, 1.0)), graph_hash(cell + vec3(1.0, 1.0, 1.0)), t.x), t.y);\n"
             "    return mix(bottom, top, t.z);\n}\n"},
    {.name = "graph_curl",
     .needs = {"graph_noise"},
     .text = "// The curl of a field of three value noises, a flow without sources or sinks that swirls smoothly over one unit, such as the flow of smoke.\nvec3 graph_curl(vec3 point) {\n    const float e = 0.01;\n    vec3 dx = vec3(e, 0.0, 0.0);\n    vec3 dy = vec3(0.0, e, 0.0);\n    vec3 dz = vec3(0.0, 0.0, e);\n"
             "    vec3 second = point + vec3(31.416, 47.853, 12.679);\n    vec3 third = point + vec3(-27.181, 19.141, 61.803);\n"
             "    float zy = graph_noise(third + dy) - graph_noise(third - dy);\n    float yz = graph_noise(second + dz) - graph_noise(second - dz);\n    float xz = graph_noise(point + dz) - graph_noise(point - dz);\n"
             "    float zx = graph_noise(third + dx) - graph_noise(third - dx);\n    float yx = graph_noise(second + dx) - graph_noise(second - dx);\n    float xy = graph_noise(point + dy) - graph_noise(point - dy);\n"
             "    return vec3(zy - yz, xz - zx, yx - xy) / (2.0 * e);\n}\n"},
    {.name = "graph_voronoi",
     .needs = {"graph_hash3"},
     .text = "// The cells of a noise with one random point in each cell of one unit around a point: the distance to the nearest point, the distance between the nearest two, which is 0 on the edges between cells, and a random number from 0 to 1 of the nearest cell.\nvec3 graph_voronoi(vec3 point) {\n    vec3 cell = floor(point);\n    float nearest = 8.0;\n    float second = 8.0;\n    float id = 0.0;\n"
             "    for (int z = -1; z <= 1; ++z) {\n        for (int y = -1; y <= 1; ++y) {\n            for (int x = -1; x <= 1; ++x) {\n                vec3 neighbor = cell + vec3(float(x), float(y), float(z));\n                vec3 random = graph_hash3(neighbor);\n                float distance = length(neighbor + random - point);\n"
             "                if (distance < nearest) {\n                    second = nearest;\n                    nearest = distance;\n                    id = random.x;\n                } else if (distance < second) {\n                    second = distance;\n                }\n            }\n        }\n    }\n    return vec3(nearest, second - nearest, id);\n}\n"},
    {.name = "graph_checker", .text = "float graph_checker(vec2 point) {\n    vec2 cell = floor(point);\n    return mod(cell.x + cell.y, 2.0);\n}\n"},
    {.name = "graph_normal_map", .text = "vec3 graph_normal_map(HaylenFragment f, vec3 texel, float strength) {\n    vec3 tangent_normal = texel * 2.0 - 1.0;\n    tangent_normal.xy *= strength;\n    return haylen_map_normal(f, tangent_normal);\n}\n"},
    {.name = "graph_rotate", .text = "vec2 graph_rotate(vec2 uv, float angle, vec2 center) {\n    vec2 offset = uv - center;\n    float c = cos(angle);\n    float s = sin(angle);\n    return vec2(c * offset.x - s * offset.y, s * offset.x + c * offset.y) + center;\n}\n"},
    {.name = "graph_sprite_frame",
     .text = "// The texture coordinates of a frame of a sheet of columns and rows of frames, counted from the top left along each row, which start again past the last frame.\nvec2 graph_sprite_frame(vec2 uv, float columns, float rows, float frame) {\n    vec2 grid = max(floor(vec2(columns, rows)), vec2(1.0));\n    float index = mod(floor(frame), grid.x * grid.y);\n"
             "    vec2 cell = vec2(mod(index, grid.x), floor(index / grid.x));\n    return (cell + clamp(uv, 0.0, 1.0)) / grid;\n}\n"},
    {.name = "graph_height_share",
     .text = "// The share of the second of two layers that shows where they blend by `t`, the higher layer showing through within `contrast` of the height of the other.\nfloat graph_height_share(float first, float second, float t, float contrast) {\n    float top = max(first + 1.0 - t, second + t) - max(contrast, 1e-4);\n"
             "    float shown_first = max(first + 1.0 - t - top, 0.0);\n    float shown_second = max(second + t - top, 0.0);\n    return shown_second / max(shown_first + shown_second, 1e-5);\n}\n"},
    {.name = "graph_matcap_uv",
     .text = "// The place on a matcap texture of a normal as the eye sees it, in a frame across the direction of the view that stays level as the camera turns.\nvec2 graph_matcap_uv(vec3 normal, vec3 view) {\n    vec3 across = normalize(vec3(view.z, 0.0, -view.x) + vec3(1e-6, 0.0, 0.0));\n    vec3 up = cross(view, across);\n"
             "    return vec2(dot(across, normal), -dot(up, normal)) * 0.495 + 0.5;\n}\n"},
    {.name = "graph_equirectangular", .text = "// The place on an equirectangular image of a direction of the world, with up at the top of the image and the direction of negative z in its middle.\nvec2 graph_equirectangular(vec3 direction) {\n    vec3 d = normalize(direction);\n    return vec2(atan(d.x, -d.z) / 6.28318530718 + 0.5, acos(clamp(d.y, -1.0, 1.0)) / 3.14159265359);\n}\n"},
    {.name = "graph_depth_fade",
     .text = "// The share from 0 to 1 by which a blended surface fades over a distance in meters in front of the opaque surface behind it, or 1 in a variant without `soft`, which reads no surface behind it.\nfloat graph_depth_fade(HaylenFragment f, float distance) {\n#ifdef HAYLEN_SOFT\n    float scene = haylen_scene_distance();\n"
             "    return scene > 0.0 ? clamp((scene - f.view_depth) / max(distance, 1e-4), 0.0, 1.0) : 1.0;\n#else\n    return 1.0;\n#endif\n}\n"},
    {.name = "graph_blur_image",
     .text = "// A blur of nine samples of the image of the pass in the weights of a binomial filter, each a radius in pixels apart.\nvec4 graph_blur_image(vec2 uv, float radius) {\n    vec2 texel = radius * haylen_post_size.zw;\n    vec4 sum = vec4(0.0);\n"
             "    for (int y = -1; y <= 1; ++y) {\n        for (int x = -1; x <= 1; ++x) {\n            float weight = (2.0 - abs(float(x))) * (2.0 - abs(float(y)));\n            sum += haylen_post_read(uv + vec2(float(x), float(y)) * texel) * weight;\n        }\n    }\n    return sum / 16.0;\n}\n"},
    {.name = "graph_scene_depth", .text = "// The distance in meters along the camera of the opaque surface behind the point, or -1 where only the sky lies behind it or in a variant without `soft`, which reads no surface behind it.\nfloat graph_scene_depth() {\n#ifdef HAYLEN_SOFT\n    return haylen_scene_distance();\n#else\n    return -1.0;\n#endif\n}\n"},
};

// The frame of the tangents of the library falls back to the texture coordinates of the mesh, so a normal map reads both whatever coordinates the graph gives it.
const std::vector<MaterialGraphWriter::Attribute> MaterialGraphWriter::kAttributes = {
    {.feature = "uv", .words = {".uv", "haylen_uv", "HAYLEN_UV", "haylen_map_normal", "haylen_tangent_frame"}},
    {.feature = "tangent", .words = {"world_tangent", "HAYLEN_TANGENT", "haylen_map_normal", "haylen_tangent_frame"}},
    {.feature = "color", .words = {".color", "haylen_color", "HAYLEN_COLOR"}},
};

MaterialGraphWriter::MaterialGraphWriter(std::string name) : file(std::move(name)) {}

MaterialGraphWriter::Source MaterialGraphWriter::write(const JsonValue& document, const std::string& file, const LibraryReader& readLibrary) {
    MaterialGraphWriter writer(file);
    if (document.kind != JsonValue::Kind::Object) {
        writer.error(document, "A material graph is an object with its \"parameters\", \"functions\", \"subgraphs\" and \"nodes\".");
        throw CompileError(std::move(writer.errors));
    }
    for (const auto& [key, value] : document.members) {
        if (key != "features" && key != "parameters" && key != "functions" && key != "subgraphs" && key != "nodes") {
            writer.error(value, std::format("The key \"{}\" is not part of a material graph, which holds \"features\", \"parameters\", \"functions\", \"subgraphs\" and \"nodes\".", key));
        }
    }
    writer.readFeatures(document);
    writer.readParameters(document);
    writer.readFunctions(document);
    writer.readSubgraphs(document);

    const JsonValue* list = document.find("nodes");
    if (list == nullptr || list->kind != JsonValue::Kind::Object) {
        writer.error(list != nullptr ? *list : document, "A material graph needs \"nodes\", an object that maps the id of each node to the node.");
    } else {
        writer.top.json = list;
        writer.readNodes(writer.top, *list);
    }
    if (!writer.errors.empty()) {
        throw CompileError(std::move(writer.errors));
    }

    const Frame frame{.graph = &writer.top};
    const bool post = writer.top.output->family->post;
    StageState vertex{.context = Context::Vertex};
    StageState fragment{.context = post ? Context::Post : Context::Fragment};
    if (!post) {
        writer.writeHook(vertex, frame);
    }
    writer.writeHook(fragment, frame);
    if (!writer.errors.empty()) {
        throw CompileError(std::move(writer.errors));
    }
    Source source = writer.assemble(vertex, fragment, readLibrary);
    source.features = std::move(writer.features);
    if (!writer.errors.empty()) {
        throw CompileError(std::move(writer.errors));
    }
    return source;
}

// Reads the names of the features that the material draws with, whose meaning belongs to the renderer that the package is for.
void MaterialGraphWriter::readFeatures(const JsonValue& document) {
    const JsonValue* list = document.find("features");
    if (list == nullptr) {
        return;
    }

    std::vector<std::string> names;
    bool valid = list->kind == JsonValue::Kind::Array;
    for (const JsonValue& item : list->items) {
        const bool named = item.kind == JsonValue::Kind::String && Names::isIdentifier(item.text);
        if (named && std::ranges::find(names, item.text) != names.end()) {
            error(item, std::format("The \"features\" of the material graph name \"{}\" twice.", item.text));
        }
        valid = valid && named;
        names.push_back(item.text);
    }
    if (!valid) {
        error(*list, "The \"features\" of a material graph are a list of the names of the features that the material draws with, such as [\"shadows\"].");
        return;
    }
    features = std::move(names);
}

void MaterialGraphWriter::readParameters(const JsonValue& document) {
    const JsonValue* list = document.find("parameters");
    if (list == nullptr) {
        return;
    }
    if (list->kind != JsonValue::Kind::Object) {
        error(*list, "The \"parameters\" of a material graph are an object that maps each name to its description.");
        return;
    }
    std::size_t textures = 0;
    for (const auto& [name, description] : list->members) {
        if (!Names::isIdentifier(name) || name.starts_with("haylen_") || name.starts_with("graph_") || name.starts_with("gl_") || name.find("__") != std::string::npos) {
            error(description, std::format("The parameter \"{}\" needs a name of letters, digits and single underscores that starts with a letter and does not start with \"haylen_\", \"graph_\" or \"gl_\".", name));
            continue;
        }
        const JsonValue* type = description.kind == JsonValue::Kind::Object ? description.find("type") : nullptr;
        static constexpr std::array<std::string_view, 5> kTypes = {"float", "vec2", "vec3", "vec4", "texture"};
        const auto known = type != nullptr && type->kind == JsonValue::Kind::String ? std::ranges::find(kTypes, type->text) : kTypes.end();
        if (known == kTypes.end()) {
            error(description, std::format("The parameter \"{}\" needs a \"type\": \"float\", \"vec2\", \"vec3\", \"vec4\" or \"texture\".", name));
            continue;
        }
        for (const auto& [key, value] : description.members) {
            static constexpr std::array<std::string_view, 5> kKeys = {"type", "color", "range", "unit", "group"};
            if (std::ranges::find(kKeys, key) == kKeys.end()) {
                error(value, std::format("The key \"{}\" is not part of the description of a parameter, which takes \"type\", \"color\", \"range\", \"unit\" and \"group\".", key));
            } else if (key == "color" && (value.kind != JsonValue::Kind::Boolean || (value.boolean && *known != "vec3" && *known != "vec4"))) {
                error(value, std::format("The \"color\" of the parameter \"{}\" is true or false, and only a \"vec3\" or a \"vec4\" is a color.", name));
            } else if (key == "range" && (value.items.size() != 2 || value.items[0].kind != JsonValue::Kind::Number || value.items[1].kind != JsonValue::Kind::Number || value.items[0].number >= value.items[1].number)) {
                error(value, std::format("The \"range\" of the parameter \"{}\" is a list of its smallest and its largest number, such as [0, 1].", name));
            } else if ((key == "unit" || key == "group") && (value.kind != JsonValue::Kind::String || value.text.find_first_of("\"\n\r") != std::string::npos)) {
                error(value, std::format("The \"{}\" of the parameter \"{}\" is a text without double quotes and line breaks.", key, name));
            }
        }

        const bool texture = *known == "texture";
        textures += texture ? 1 : 0;
        parameters[name] = {.name = name, .size = texture ? 0 : static_cast<int>(known - kTypes.begin()) + 1, .texture = texture, .json = &description};
    }
    if (textures > kMaxTextures) {
        error(*list, std::format("The graph declares {} textures, while a material reads at most {}.", textures, kMaxTextures));
    }
}

// Reads the typed GLSL functions of the graph, each with its inputs, the type it returns and its code, a text or a list of lines.
void MaterialGraphWriter::readFunctions(const JsonValue& document) {
    const JsonValue* list = document.find("functions");
    if (list == nullptr) {
        return;
    }
    if (list->kind != JsonValue::Kind::Object) {
        error(*list, "The \"functions\" of a material graph are an object that maps each name to its inputs, the type it returns and its code.");
        return;
    }
    for (const auto& [name, json] : list->members) {
        if (!checkName(name, json, "function")) {
            continue;
        }
        if (json.kind != JsonValue::Kind::Object) {
            error(json, std::format("The function \"{}\" is an object with its \"inputs\", the type it \"returns\" and its \"code\".", name));
            continue;
        }
        for (const auto& [key, value] : json.members) {
            if (key != "inputs" && key != "returns" && key != "code") {
                error(value, std::format("The key \"{}\" is not part of the function \"{}\", which takes \"inputs\", \"returns\" and \"code\".", key, name));
            }
        }

        Function function{.name = name, .inputs = readPorts(json, "inputs", std::format("function \"{}\"", name)), .json = &json};
        const JsonValue* returns = json.find("returns");
        const std::optional<int> size = returns != nullptr && returns->kind == JsonValue::Kind::String ? sizeOf(returns->text) : std::nullopt;
        if (!size) {
            error(returns != nullptr ? *returns : json, std::format("The function \"{}\" needs the type it \"returns\": \"float\", \"vec2\", \"vec3\" or \"vec4\".", name));
            continue;
        }
        function.size = *size;

        const JsonValue* code = json.find("code");
        if (code != nullptr && code->kind == JsonValue::Kind::String) {
            std::size_t start = 0;
            while (start <= code->text.size()) {
                const std::size_t end = std::min(code->text.find('\n', start), code->text.size());
                function.code.emplace_back(code->text.substr(start, end - start), code->line);
                start = end + 1;
            }
        } else if (code != nullptr && code->kind == JsonValue::Kind::Array && std::ranges::all_of(code->items, [](const JsonValue& item) { return item.kind == JsonValue::Kind::String && item.text.find('\n') == std::string::npos; })) {
            for (const JsonValue& item : code->items) {
                function.code.emplace_back(item.text, item.line);
            }
        } else {
            error(code != nullptr ? *code : json, std::format("The \"code\" of the function \"{}\" is the GLSL of its body, a text or a list of its lines.", name));
            continue;
        }
        functions[name] = std::move(function);
    }
}

// Reads the subgraphs, each with its typed inputs and outputs and its nodes, whose "input" nodes take the inputs and whose "return" node gives the outputs.
void MaterialGraphWriter::readSubgraphs(const JsonValue& document) {
    const JsonValue* list = document.find("subgraphs");
    if (list == nullptr) {
        return;
    }
    if (list->kind != JsonValue::Kind::Object) {
        error(*list, "The \"subgraphs\" of a material graph are an object that maps each name to its inputs, outputs and nodes.");
        return;
    }
    for (const auto& [name, json] : list->members) {
        if (!checkName(name, json, "subgraph") || functions.contains(name)) {
            if (functions.contains(name)) {
                error(json, std::format("The subgraph \"{}\" has the name of a function of the graph. Give it a name of its own.", name));
            }
            continue;
        }
        if (json.kind != JsonValue::Kind::Object) {
            error(json, std::format("The subgraph \"{}\" is an object with its \"inputs\", \"outputs\" and \"nodes\".", name));
            continue;
        }
        for (const auto& [key, value] : json.members) {
            if (key != "inputs" && key != "outputs" && key != "nodes") {
                error(value, std::format("The key \"{}\" is not part of the subgraph \"{}\", which takes \"inputs\", \"outputs\" and \"nodes\".", key, name));
            }
        }
        const std::string what = std::format("subgraph \"{}\"", name);
        Graph graph{.name = name, .inputs = readPorts(json, "inputs", what), .outputs = readPorts(json, "outputs", what), .json = &json};
        if (graph.outputs.empty()) {
            error(json, std::format("The subgraph \"{}\" needs \"outputs\", at least one.", name));
        }
        subgraphs[name] = std::move(graph);
    }

    // The nodes are read once every subgraph is known, so a subgraph calls another whatever their order.
    for (auto& [name, graph] : subgraphs) {
        const JsonValue* nodes = graph.json->find("nodes");
        if (nodes == nullptr || nodes->kind != JsonValue::Kind::Object) {
            error(nodes != nullptr ? *nodes : *graph.json, std::format("The subgraph \"{}\" needs \"nodes\", an object that maps the id of each node to the node.", name));
            continue;
        }
        readNodes(graph, *nodes);
    }
}

// A function or a subgraph takes a name of its own that no kind of node or output takes, which names the type of the nodes that call it.
bool MaterialGraphWriter::checkName(const std::string& name, const JsonValue& place, std::string_view what) {
    const bool reserved = findKind(name) != nullptr || findFamily(name) != nullptr || name == "input" || name == "return";
    if (!Names::isIdentifier(name) || name.starts_with("haylen_") || name.starts_with("graph_") || name.starts_with("gl_") || name.find("__") != std::string::npos || reserved) {
        error(place, std::format("The {} \"{}\" needs a name of letters, digits and single underscores that starts with a letter, does not start with \"haylen_\", \"graph_\" or \"gl_\" and is no kind of node or output.", what, name));
        return false;
    }
    return true;
}

std::vector<MaterialGraphWriter::Port> MaterialGraphWriter::readPorts(const JsonValue& owner, std::string_view key, std::string_view what) {
    std::vector<Port> ports;
    const JsonValue* list = owner.find(key);
    if (list == nullptr) {
        return ports;
    }
    if (list->kind != JsonValue::Kind::Object) {
        error(*list, std::format("The \"{}\" of the {} are an object that maps each name to its type.", key, what));
        return ports;
    }
    for (const auto& [name, type] : list->members) {
        const std::optional<int> size = type.kind == JsonValue::Kind::String ? sizeOf(type.text) : std::nullopt;
        if (!Names::isIdentifier(name) || name.starts_with("gl_") || name.find("__") != std::string::npos) {
            error(type, std::format("The name \"{}\" of the {} needs letters, digits and single underscores and starts with a letter.", name, what));
        } else if (!size) {
            error(type, std::format("The \"{}\" of the {} is \"float\", \"vec2\", \"vec3\" or \"vec4\".", name, what));
        } else {
            ports.push_back({.name = name, .size = *size});
        }
    }
    return ports;
}

void MaterialGraphWriter::readNodes(Graph& graph, const JsonValue& list) {
    const bool sub = !graph.name.empty();
    for (const auto& [id, json] : list.members) {
        const JsonValue* type = json.kind == JsonValue::Kind::Object ? json.find("type") : nullptr;
        if (type == nullptr || type->kind != JsonValue::Kind::String) {
            error(json, std::format("The node \"{}\" needs a \"type\".", id));
            continue;
        }

        Node node{.id = id, .json = &json};
        std::vector<std::string_view> inputNames;
        std::vector<std::string_view> keys = {"type", "inputs"};
        const auto function = functions.find(type->text);
        const auto subgraph = subgraphs.find(type->text);
        if (sub && type->text == "input") {
            const JsonValue* name = json.find("name");
            const auto port = name != nullptr ? std::ranges::find(graph.inputs, name->text, &Port::name) : graph.inputs.end();
            if (port == graph.inputs.end()) {
                error(json, std::format("The node \"{}\" needs the \"name\" of an input of the subgraph \"{}\".", id, graph.name));
                continue;
            }
            node.input = name->text;
            keys = {"type", "name"};
        } else if (sub && type->text == "return") {
            node.returns = true;
            for (const Port& port : graph.outputs) {
                inputNames.push_back(port.name);
            }
        } else if (const Family* family = findFamily(type->text); family != nullptr && !sub) {
            node.family = family;
            for (const Field& field : family->fields) {
                inputNames.push_back(field.name);
            }
            if (family->name == "fog") {
                keys.emplace_back("steps");
            }
        } else if (const Kind* kind = findKind(type->text); kind != nullptr) {
            node.kind = kind;
            for (const Input& input : kind->inputs) {
                inputNames.push_back(input.name);
            }
            if (kind->texture) {
                keys.emplace_back("texture");
            }
            if (!kind->outputs.empty()) {
                keys.emplace_back("steps");
            }
        } else if (subgraph != subgraphs.end()) {
            node.subgraph = &subgraph->second;
            for (const Port& port : subgraph->second.inputs) {
                inputNames.push_back(port.name);
            }
        } else if (function != functions.end()) {
            node.function = &function->second;
            for (const Port& port : function->second.inputs) {
                inputNames.push_back(port.name);
            }
        } else {
            error(*type, std::format("The node \"{}\" has the type \"{}\", which is no kind of node, output, subgraph or function of a material graph.", id, type->text));
            continue;
        }

        for (const auto& [key, value] : json.members) {
            if (std::ranges::find(keys, key) == keys.end()) {
                error(value, std::format("The key \"{}\" is not part of the node \"{}\".", key, id));
            } else if (key == "texture" && value.kind == JsonValue::Kind::String) {
                node.texture = value.text;
            } else if (key == "steps" && (value.kind != JsonValue::Kind::Number || value.number != std::floor(value.number) || value.number < 1 || value.number > kMaxSteps)) {
                error(value, std::format("The \"steps\" of the node \"{}\" are a whole number from 1 to {}.", id, kMaxSteps));
            } else if (key == "steps") {
                node.steps = static_cast<int>(value.number);
            }
        }
        if (node.kind != nullptr && node.kind->texture && !node.texture.empty()) {
            const auto parameter = parameters.find(node.texture);
            if (parameter == parameters.end() || !parameter->second.texture) {
                error(json, std::format("The \"texture\" of the node \"{}\" names no parameter of the type \"texture\".", id));
            }
        }
        const JsonValue* inputs = json.find("inputs");
        if (inputs != nullptr && inputs->kind != JsonValue::Kind::Object) {
            error(*inputs, std::format("The \"inputs\" of the node \"{}\" are an object that maps the name of each input to its value.", id));
        } else if (inputs != nullptr) {
            for (const auto& [name, value] : inputs->members) {
                if (std::ranges::find(inputNames, name) == inputNames.end()) {
                    error(value, std::format("The node \"{}\" has no input \"{}\".", id, name));
                }
            }
        }

        const auto [entry, inserted] = graph.nodes.emplace(id, std::move(node));
        if (entry->second.family == nullptr && !entry->second.returns) {
            continue;
        }
        if (graph.output != nullptr) {
            error(json, sub ? std::format("The node \"{}\" is a second \"return\" of the subgraph \"{}\", which has one.", id, graph.name) : std::format("The node \"{}\" is a second output of the graph, which has one.", id));
            continue;
        }
        graph.output = &entry->second;
    }
    if (graph.output == nullptr) {
        error(list, sub ? std::format("The subgraph \"{}\" has no node of the type \"return\".", graph.name) : "The graph has no output. Add a node of the type \"surface\", \"unlit\", \"toon\", \"hair\", \"particle\", \"sky\", \"fog\" or \"post\".");
    }
}

// Writes the fields of the output that run in the hook, in the order of the fields, and the nodes they need before them.
void MaterialGraphWriter::writeHook(StageState& state, const Frame& frame) {
    const Node& output = *top.output;
    const Family& family = *output.family;
    const int line = output.json->line;
    const std::string_view start = state.context == Context::Vertex ? family.vertexStart : family.fragmentStart;
    for (std::size_t from = 0; from < start.size();) {
        const std::size_t end = std::min(start.find('\n', from), start.size());
        state.lines.emplace_back(std::format("    {}", start.substr(from, end - from)), line);
        from = end + 1;
    }

    const JsonValue* inputs = output.json->find("inputs");
    for (const Field& field : family.fields) {
        const JsonValue* link = inputs != nullptr && inputs->kind == JsonValue::Kind::Object ? inputs->find(field.name) : nullptr;
        if (field.context != state.context) {
            continue;
        }
        if (field.field) {
            if (link == nullptr) {
                error(*output.json, std::format("The output \"{}\" needs its \"{}\".", output.id, field.name));
                continue;
            }
            const std::optional<std::string> density = writeField(state, frame, *link, output, field.name);
            if (!density) {
                continue;
            }

            // The fog marches its density along the segment of the ray inside the box, which starts at the point that the pixel shows.
            const int steps = output.steps != 0 ? output.steps : 32;
            const std::string count = number(static_cast<float>(steps));
            const std::vector<std::string> march = {
                "    HaylenFogSegment segment = haylen_fog_segment(f);", "    float optical = 0.0;", std::format("    for (int index = 0; index < {}; ++index) {{", steps), std::format("        vec3 point = mix(segment.start, segment.end, (float(index) + 0.5) / {});", count), std::format("        optical += max({}(f, point), 0.0);", *density), "    }", "    s.position = segment.start;", std::format("    s.alpha = 1.0 - exp(-optical * segment.meters / {});", count),
            };
            for (const std::string& text : march) {
                state.lines.emplace_back(text, link->line);
            }
            continue;
        }
        if (link == nullptr) {
            continue;
        }
        const std::optional<Value> value = resolve(state, frame, *link, field.size, output, field.name);
        if (value) {
            const std::string code = cast(*value, field.size);
            const std::string statement = std::vformat(field.statement, std::make_format_args(code));
            state.lines.emplace_back(std::format("    {}", statement), link->line);
        }
    }
    if (state.context == Context::Post && (inputs == nullptr || inputs->find("color") == nullptr)) {
        state.lines.emplace_back("    return p.color;", line);
    }
}

// The value of an input: a number, a list of two to four numbers, a node with the output it names, or a parameter, with the channels that the link picks. A value of one number fills an input of any size.
std::optional<MaterialGraphWriter::Value> MaterialGraphWriter::resolve(StageState& state, const Frame& frame, const JsonValue& link, int size, const Node& node, std::string_view input) {
    std::optional<Value> value;
    if (link.kind == JsonValue::Kind::Number) {
        value = Value{.size = 1, .constant = std::array<float, 4>{static_cast<float>(link.number), 0.0F, 0.0F, 0.0F}};
    } else if (link.kind == JsonValue::Kind::Array && link.items.size() >= 2 && link.items.size() <= 4 && std::ranges::all_of(link.items, [](const JsonValue& item) { return item.kind == JsonValue::Kind::Number; })) {
        std::array<float, 4> numbers{};
        for (std::size_t index = 0; index < link.items.size(); ++index) {
            numbers[index] = static_cast<float>(link.items[index].number);
        }
        value = Value{.size = static_cast<int>(link.items.size()), .constant = numbers};
    } else if (const JsonValue* target = link.kind == JsonValue::Kind::Object ? link.find("node") : nullptr; target != nullptr && target->kind == JsonValue::Kind::String) {
        const auto found = frame.graph->nodes.find(target->text);
        if (found == frame.graph->nodes.end() || found->second.family != nullptr || found->second.returns) {
            error(link, std::format("The input \"{}\" of the node \"{}\" links the node \"{}\", which the graph does not hold.", input, node.id, target->text));
            return std::nullopt;
        }
        const JsonValue* output = link.find("output");
        if (output != nullptr && output->kind != JsonValue::Kind::String) {
            error(*output, std::format("The \"output\" of the input \"{}\" of the node \"{}\" is the name of an output of the node \"{}\".", input, node.id, target->text));
            return std::nullopt;
        }
        value = evaluate(state, frame, found->second, output != nullptr ? std::string_view(output->text) : std::string_view(), link);
    } else if (const JsonValue* name = link.kind == JsonValue::Kind::Object ? link.find("parameter") : nullptr; name != nullptr && name->kind == JsonValue::Kind::String) {
        const auto found = parameters.find(name->text);
        if (found == parameters.end() || found->second.texture) {
            error(link, std::format("The input \"{}\" of the node \"{}\" reads the parameter \"{}\", which the graph does not declare as a number or a vector.", input, node.id, name->text));
            return std::nullopt;
        }
        state.parameters.insert(found->first);
        value = Value{.size = found->second.size, .code = found->first};
    } else {
        error(link, std::format("The input \"{}\" of the node \"{}\" needs a number, a list of 2 to 4 numbers, {{\"node\": id}} or {{\"parameter\": name}}.", input, node.id));
        return std::nullopt;
    }
    if (!value) {
        return std::nullopt;
    }
    if (value->constant && !std::ranges::all_of(*value->constant, [](float component) { return std::isfinite(component); })) {
        error(link, std::format("The input \"{}\" of the node \"{}\" holds a number too large for a float.", input, node.id));
        return std::nullopt;
    }

    if (link.kind == JsonValue::Kind::Object) {
        for (const auto& [key, item] : link.members) {
            if (key != "node" && key != "parameter" && key != "channels" && key != "output") {
                error(item, std::format("The key \"{}\" is not part of a link, which takes \"node\" with its \"output\" or \"parameter\", and \"channels\".", key));
            }
        }
        if (const JsonValue* channels = link.find("channels"); channels != nullptr) {
            value = swizzle(*value, *channels, node, input);
        }
    }
    if (value && size != 0 && value->size != size && value->size != 1) {
        error(link, std::format("The input \"{}\" of the node \"{}\" takes a {}, while its value is a {}.", input, node.id, typeName(size), typeName(value->size)));
        return std::nullopt;
    }
    return value;
}

// The value of an output of a node in the hook, written once however many inputs link it. A node on the path that reaches it again closes a cycle.
std::optional<MaterialGraphWriter::Value> MaterialGraphWriter::evaluate(StageState& state, const Frame& frame, const Node& node, std::string_view output, const JsonValue& place) {
    const std::size_t outputs = node.subgraph != nullptr ? node.subgraph->outputs.size() : node.kind != nullptr ? node.kind->outputs.size() : 0;
    const bool named = node.subgraph != nullptr ? std::ranges::find(node.subgraph->outputs, output, &Port::name) != node.subgraph->outputs.end() : node.kind != nullptr && std::ranges::find(node.kind->outputs, output) != node.kind->outputs.end();
    if (outputs > 1 && !named) {
        error(place, std::format("The link to the node \"{}\" needs the \"output\" it reads, one of the outputs of the node.", node.id));
        return std::nullopt;
    }
    if (outputs <= 1 && !output.empty() && !named) {
        error(place, std::format("The node \"{}\" has no output \"{}\".", node.id, output));
        return std::nullopt;
    }
    if (output.empty() && node.subgraph != nullptr) {
        output = node.subgraph->outputs.front().name;
    }

    const std::string key = std::format("{}{}.{}", frame.prefix, node.id, output);
    if (const auto known = state.values.find(key); known != state.values.end()) {
        return known->second;
    }
    if (const auto open = std::ranges::find(state.visiting, key); open != state.visiting.end()) {
        std::vector<std::string> cycle;
        for (auto item = open; item != state.visiting.end(); ++item) {
            const std::size_t start = item->rfind('/') + 1;
            cycle.push_back(std::format("\"{}\"", item->substr(start, item->rfind('.') - start)));
        }
        error(*node.json, std::format("The nodes {} form a cycle, so none of them has a value. Remove one of their links.", Names::joined(cycle, "and")));
        return std::nullopt;
    }

    state.visiting.push_back(key);
    std::optional<Value> value;
    if (!node.input.empty()) {
        value = evaluateInput(state, frame, node);
    } else if (node.subgraph != nullptr) {
        value = evaluateSubgraph(state, frame, node, output, place);
    } else {
        value = evaluateKind(state, frame, node, output);
    }
    state.visiting.pop_back();
    if (value) {
        state.values[key] = *value;
    }
    return value;
}

// An input node of a subgraph takes the value that the node that calls the subgraph links to the input.
std::optional<MaterialGraphWriter::Value> MaterialGraphWriter::evaluateInput(StageState& state, const Frame& frame, const Node& node) {
    const Node& call = *frame.call;
    const Port& port = *std::ranges::find(frame.graph->inputs, node.input, &Port::name);
    const JsonValue* links = call.json->find("inputs");
    const JsonValue* link = links != nullptr && links->kind == JsonValue::Kind::Object ? links->find(port.name) : nullptr;
    if (link == nullptr) {
        error(*call.json, std::format("The node \"{}\" needs its input \"{}\".", call.id, port.name));
        return std::nullopt;
    }
    return resolve(state, *frame.caller, *link, port.size, call, port.name);
}

// A subgraph writes its nodes into the hook that calls it, in a frame of its own, so each call keeps its own values while equal expressions still merge.
std::optional<MaterialGraphWriter::Value> MaterialGraphWriter::evaluateSubgraph(StageState& state, const Frame& frame, const Node& node, std::string_view output, const JsonValue& place) {
    const Graph& graph = *node.subgraph;
    for (const Frame* outer = &frame; outer != nullptr; outer = outer->caller) {
        if (outer->graph == &graph) {
            error(place, std::format("The subgraph \"{}\" calls itself through the node \"{}\", so it never ends.", graph.name, node.id));
            return std::nullopt;
        }
    }
    if (graph.output == nullptr) {
        return std::nullopt;
    }

    const Frame inner{.graph = &graph, .prefix = std::format("{}{}/", frame.prefix, node.id), .caller = &frame, .call = &node};
    const Port& port = *std::ranges::find(graph.outputs, output, &Port::name);
    const JsonValue* links = graph.output->json->find("inputs");
    const JsonValue* link = links != nullptr && links->kind == JsonValue::Kind::Object ? links->find(port.name) : nullptr;
    if (link == nullptr) {
        error(*graph.output->json, std::format("The \"return\" of the subgraph \"{}\" needs its output \"{}\".", graph.name, port.name));
        return std::nullopt;
    }
    std::optional<Value> value = resolve(state, inner, *link, port.size, *graph.output, port.name);
    if (value && value->size == 1 && port.size > 1) {
        value = Value{.size = port.size, .code = cast(*value, port.size)};
    }
    return value;
}

std::optional<MaterialGraphWriter::Value> MaterialGraphWriter::evaluateKind(StageState& state, const Frame& frame, const Node& node, std::string_view output) {
    const JsonValue* links = node.json->find("inputs");
    const auto linkOf = [links](std::string_view name) { return links != nullptr && links->kind == JsonValue::Kind::Object ? links->find(name) : nullptr; };
    if (node.function != nullptr) {
        const Function& function = *node.function;
        std::vector<std::string> arguments;
        bool complete = true;
        for (const Port& port : function.inputs) {
            const JsonValue* link = linkOf(port.name);
            std::optional<Value> value;
            if (link == nullptr) {
                error(*node.json, std::format("The node \"{}\" needs its input \"{}\".", node.id, port.name));
            } else {
                value = resolve(state, frame, *link, port.size, node, port.name);
            }
            complete = complete && value.has_value();
            arguments.push_back(value ? cast(*value, port.size) : std::string());
        }
        if (!complete) {
            return std::nullopt;
        }
        state.functions.insert(function.name);
        std::string call = std::format("graph_function_{}(", function.name);
        for (std::size_t index = 0; index < arguments.size(); ++index) {
            call += (index == 0 ? "" : ", ") + arguments[index];
        }
        return Value{.size = function.size, .code = store(state, function.size, call + ")", node.json->line)};
    }

    const Kind& kind = *node.kind;
    if ((kind.contexts & maskOf(state.context)) == 0) {
        error(*node.json, std::format("The node \"{}\" of the type \"{}\" cannot run in {}.", node.id, kind.name, describe(state.context)));
        return std::nullopt;
    }
    const bool image = kind.image && node.texture.empty() && state.context == Context::Post;
    if (kind.texture && node.texture.empty() && !image) {
        error(*node.json, std::format("The node \"{}\" needs a \"texture\" that names a parameter of the type \"texture\"{}.", node.id, kind.image ? ", or reads the image of the pass in a post material without one" : ""));
        return std::nullopt;
    }

    // A march reads its field at many points of the pixel, so the field becomes a function of the point.
    if (!kind.outputs.empty()) {
        const std::string marchKey = frame.prefix + node.id;
        if (output == "normal") {
            const std::optional<Value> position = evaluate(state, frame, node, "position", *node.json);
            if (!position) {
                return std::nullopt;
            }
            return writeMarch(state, node, state.marches.at(marchKey), *position, output);
        }
        const JsonValue* field = linkOf("distance");
        if (field == nullptr) {
            error(*node.json, std::format("The node \"{}\" needs its input \"distance\".", node.id));
            return std::nullopt;
        }
        const std::optional<std::string> function = writeField(state, frame, *field, node, "distance");
        const JsonValue* reachLink = linkOf("maxDistance");
        const std::optional<Value> reach = reachLink != nullptr ? resolve(state, frame, *reachLink, 1, node, "maxDistance") : Value{.size = 1, .constant = std::array<float, 4>{*kind.inputs[1].fallback, 0.0F, 0.0F, 0.0F}};
        if (!function || !reach) {
            return std::nullopt;
        }
        state.marches[marchKey] = *function;
        return writeMarch(state, node, *function, *reach, output);
    }

    std::vector<Value> inputs;
    bool complete = true;
    for (const Input& input : kind.inputs) {
        const JsonValue* link = linkOf(input.name);
        std::optional<Value> value;
        if (link != nullptr) {
            value = resolve(state, frame, *link, input.size, node, input.name);
        } else if (input.fallback) {
            value = Value{.size = 1, .constant = std::array<float, 4>{*input.fallback, 0.0F, 0.0F, 0.0F}};
        } else if (const Kind* source = input.source.empty() ? nullptr : findKind(input.source); source != nullptr && (source->contexts & maskOf(state.context)) != 0) {
            value = Value{.size = source->size, .code = contextCode(*source, state.context)};
        } else {
            error(*node.json, std::format("The node \"{}\" needs its input \"{}\" in {}.", node.id, input.name, describe(state.context)));
        }
        complete = complete && value.has_value();
        inputs.push_back(value.value_or(Value{}));
    }
    if (!complete) {
        return std::nullopt;
    }

    // The generic inputs take the size of the widest of them, and a single number fills any size.
    int generic = 1;
    for (std::size_t index = 0; index < kind.inputs.size(); ++index) {
        if (kind.inputs[index].size != 0 || inputs[index].size == 1) {
            continue;
        }
        if (generic != 1 && inputs[index].size != generic) {
            error(*node.json, std::format("The input \"{}\" of the node \"{}\" is a {}, while its other inputs are a {}. Pick the channels of one of them.", kind.inputs[index].name, node.id, typeName(inputs[index].size), typeName(generic)));
            return std::nullopt;
        }
        generic = inputs[index].size;
    }

    std::optional<Value> value = compute(state, node, inputs, generic, node.json->line);
    if (value) {
        value->size = kind.size == 0 ? generic : kind.size;
    }
    return value;
}

// Writes the value that a link gives as a function of a point of the world, `float graph_field_<n>(HaylenFragment f, vec3 point)`, in whose nodes the position of the world is the point, and returns its name.
std::optional<std::string> MaterialGraphWriter::writeField(StageState& state, const Frame& frame, const JsonValue& link, const Node& node, std::string_view input) {
    StageState field{.context = Context::Field};
    const std::optional<Value> value = resolve(field, frame, link, 1, node, input);
    if (!value) {
        return std::nullopt;
    }

    const std::string name = std::format("graph_field_{}", state.fieldCount++);
    state.fieldCode.emplace_back(std::format("// The field of the input \"{}\" of the node \"{}\" at a point of the world.", input, node.id), node.json->line);
    state.fieldCode.emplace_back(std::format("float {}(HaylenFragment f, vec3 point) {{", name), node.json->line);
    state.fieldCode.insert(state.fieldCode.end(), field.lines.begin(), field.lines.end());
    state.fieldCode.emplace_back(std::format("    return {};", cast(*value, 1)), link.line);
    state.fieldCode.emplace_back("}", node.json->line);
    state.fieldCode.emplace_back("", node.json->line);
    state.helpers.insert(field.helpers.begin(), field.helpers.end());
    state.parameters.insert(field.parameters.begin(), field.parameters.end());
    state.functions.insert(field.functions.begin(), field.functions.end());
    return name;
}

// Marches the ray of the pixel through a field of signed distances: the position where it reaches the shape, which discards the pixel where the ray misses it, or the normal of the shape there.
std::optional<MaterialGraphWriter::Value> MaterialGraphWriter::writeMarch(StageState& state, const Node& node, const std::string& field, const Value& reach, std::string_view output) {
    const std::string index = field.substr(std::string_view("graph_field_").size());
    const int line = node.json->line;
    if (output == "normal") {
        return Value{.size = 3, .code = store(state, 3, std::format("graph_march_normal_{}(f, {})", index, reach.code), line)};
    }

    const int steps = node.steps != 0 ? node.steps : 64;
    const std::vector<std::string> march = {
        std::format("// Marches the ray of the pixel from the point of the mesh through the distances of the field of the node \"{}\" until it reaches the shape within the precision of the distance, and discards the pixel where the ray passes the reach or the steps end first.", node.id), std::format("vec3 graph_march_{}(HaylenFragment f, float reach) {{", index), "    float travelled = 0.0;", std::format("    for (int index = 0; index < {}; ++index) {{", steps), "        vec3 point = f.world_position + f.ray_direction * travelled;", std::format("        float distance = {}(f, point);", field), "        if (distance < 1e-4 * (1.0 + travelled)) {", "            return point;", "        }", "        travelled += distance;", "        if (travelled > reach) {", "            break;", "        }", "    }", "    discard;", "    return f.world_position;", "}", "", std::format("// The normal of the shape of the field of the node \"{}\" at a point, from the change of its distance around the point.", node.id), std::format("vec3 graph_march_normal_{}(HaylenFragment f, vec3 point) {{", index), "    const vec2 offset = vec2(1.0, -1.0) * 0.0005;", std::format("    return normalize(offset.xyy * {0}(f, point + offset.xyy) + offset.yyx * {0}(f, point + offset.yyx) + offset.yxy * {0}(f, point + offset.yxy) + offset.xxx * {0}(f, point + offset.xxx));", field), "}", "",
    };
    for (const std::string& text : march) {
        state.fieldCode.emplace_back(text, line);
    }
    return Value{.size = 3, .code = store(state, 3, std::format("graph_march_{}(f, {})", index, cast(reach, 1)), line)};
}

// Folds a node whose inputs are all constants, and otherwise writes its expression into a variable of the hook, or reuses the variable of the same expression.
std::optional<MaterialGraphWriter::Value> MaterialGraphWriter::compute(StageState& state, const Node& node, std::vector<Value>& inputs, int size, int line) {
    const Kind& kind = *node.kind;
    const bool image = kind.image && node.texture.empty();
    std::string code = image ? std::string(kind.post) : contextCode(kind, state.context);
    if (kind.inputs.empty()) {
        return Value{.size = kind.size, .code = std::move(code)};
    }
    const bool constant = std::ranges::all_of(inputs, [](const Value& input) { return input.constant.has_value(); });
    if (constant && kind.fold != Fold::None) {
        Value folded = fold(kind, inputs, size);
        if (!std::ranges::all_of(*folded.constant, [](float number) { return std::isfinite(number); })) {
            error(*node.json, std::format("The node \"{}\" folds its constant inputs to a number that is not finite, such as a division by zero. Change its inputs.", node.id));
            return std::nullopt;
        }
        return folded;
    }

    std::vector<std::string> arguments;
    for (std::size_t index = 0; index < inputs.size(); ++index) {
        arguments.push_back(cast(inputs[index], kind.inputs[index].size == 0 ? size : kind.inputs[index].size));
    }
    if (kind.texture && !image) {
        arguments.push_back(node.texture);
        state.parameters.insert(node.texture);
    }
    const std::string lod = state.context == Context::Vertex || state.context == Context::Field ? "_lod" : "";
    for (const std::string_view helper : image ? std::vector<std::string_view>{"graph_blur_image"} : kind.helpers) {
        std::string name(helper);
        if (const std::size_t at = name.find('@'); at != std::string::npos) {
            name.replace(at, 1, node.texture);
        }
        if (const std::size_t mark = name.find("LOD"); mark != std::string::npos) {
            name.replace(mark, 3, lod);
        }
        state.helpers.insert(std::move(name));
    }

    std::string expression;
    for (std::size_t at = 0; at < code.size(); ++at) {
        const std::size_t close = code[at] == '{' ? code.find('}', at) : std::string::npos;
        if (close == std::string::npos) {
            expression += code[at];
            continue;
        }
        expression += arguments[static_cast<std::size_t>(std::stoi(code.substr(at + 1, close - at - 1)))];
        at = close;
    }
    state.readsDepth = state.readsDepth || expression.find("haylen_post_distance") != std::string::npos;
    state.readsNormals = state.readsNormals || expression.find("haylen_post_normal") != std::string::npos;

    const int resultSize = kind.size == 0 ? size : kind.size;
    return Value{.size = resultSize, .code = store(state, resultSize, expression, line)};
}

// Keeps an expression in a variable of the hook, once for each distinct expression.
std::string MaterialGraphWriter::store(StageState& state, int size, const std::string& expression, int line) {
    const std::string key = std::format("{} {}", typeName(size), expression);
    if (const auto known = state.expressions.find(key); known != state.expressions.end()) {
        return known->second;
    }
    std::string variable = std::format("g{}", state.expressions.size());
    state.lines.emplace_back(std::format("    {} {} = {};", typeName(size), variable, expression), line);
    state.expressions.emplace(key, variable);
    return variable;
}

std::optional<MaterialGraphWriter::Value> MaterialGraphWriter::swizzle(const Value& value, const JsonValue& channels, const Node& node, std::string_view input) {
    static constexpr std::string_view kPosition = "xyzw";
    static constexpr std::string_view kColor = "rgba";
    const bool text = channels.kind == JsonValue::Kind::String && !channels.text.empty() && channels.text.size() <= 4;
    const std::string_view names = text && kColor.find(channels.text.front()) != std::string_view::npos ? kColor : kPosition;
    std::vector<int> picked;
    for (const char channel : text ? channels.text : std::string()) {
        const std::size_t index = names.find(channel);
        if (index == std::string_view::npos || static_cast<int>(index) >= value.size) {
            picked.clear();
            break;
        }
        picked.push_back(static_cast<int>(index));
    }
    if (picked.empty()) {
        error(channels, std::format("The \"channels\" of the input \"{}\" of the node \"{}\" need one to four of \"{}\" or of \"{}\" that its {} holds.", input, node.id, kPosition.substr(0, static_cast<std::size_t>(value.size)), kColor.substr(0, static_cast<std::size_t>(value.size)), typeName(value.size)));
        return std::nullopt;
    }

    Value result{.size = static_cast<int>(picked.size())};
    if (value.constant) {
        std::array<float, 4> numbers{};
        for (std::size_t index = 0; index < picked.size(); ++index) {
            numbers[index] = value.size == 1 ? (*value.constant)[0] : (*value.constant)[static_cast<std::size_t>(picked[index])];
        }
        result.constant = numbers;
        return result;
    }
    const bool simple = std::ranges::all_of(value.code, [](char character) { return std::isalnum(static_cast<unsigned char>(character)) != 0 || character == '_' || character == '.'; });
    const std::string operand = simple ? value.code : std::format("({})", value.code);
    result.code = value.size == 1 ? cast(value, result.size) : std::format("{}.{}", operand, channels.text);
    return result;
}

MaterialGraphWriter::Source MaterialGraphWriter::assemble(const StageState& vertex, const StageState& fragment, const LibraryReader& readLibrary) {
    const Family& family = *top.output->family;
    const int line = top.output->json->line;
    Source source;
    addLines(source, std::format("// The {} shader of the material graph \"{}\", which haylen-shaderc writes from the graph.\n@include {}\n", family.name, file, family.include), line);

    std::set<std::string> members = vertex.parameters;
    members.insert(fragment.parameters.begin(), fragment.parameters.end());
    const bool fragmentBlock = std::ranges::any_of(fragment.parameters, [this](const std::string& name) { return !parameters.at(name).texture; });
    if (family.post) {
        std::string head = "\n@fs graph_post_fs\n@include_block haylen_post3d_fragment\n";
        head += fragment.readsDepth ? "@include_block haylen_post3d_depth\n" : "";
        head += fragment.readsNormals ? "@include_block haylen_post3d_normals\n" : "";
        addLines(source, head, line);
        addBody(source, fragment, members, true);
        addLines(source, "vec4 haylen_post(HaylenPost p) {", line);
        for (const auto& [text, at] : fragment.lines) {
            addLines(source, text, at);
        }
        addLines(source, "}\n\n@include_block haylen_post3d_main\n@end\n\n@program graph_post haylen_post3d_vs graph_post_fs", line);
        return source;
    }

    for (const StageState* state : {&vertex, &fragment}) {
        const bool fragmentStage = state == &fragment;
        const std::string_view block = fragmentStage ? family.fragmentBlock : family.vertexBlock;
        addLines(source, std::format("\n@block {}", fragmentStage ? "surface_fragment" : "surface_vertex"), line);
        if (!block.empty()) {
            addLines(source, std::format("@include_block {}", block), line);
        }
        addLines(source, "", line);
        addBody(source, *state, members, fragmentStage || !fragmentBlock);
        addLines(source, fragmentStage ? "void haylen_surface(HaylenFragment f, inout HaylenSurface s) {" : "void haylen_vertex(inout HaylenVertex v) {", line);
        for (const auto& [text, at] : state->lines) {
            addLines(source, text, at);
        }
        addLines(source, "}\n@end", line);
    }
    addLines(source, writeVariants(source.text, readLibrary), line);
    return source;
}

// Adds what a hook reads before it: the parameters, the helpers, the functions of the graph and the functions of its fields and marches.
void MaterialGraphWriter::addBody(Source& source, const StageState& state, const std::set<std::string>& members, bool properties) const {
    const int line = top.output->json->line;
    const std::string declarations = declareParameters(state, members, properties);
    if (!declarations.empty()) {
        addLines(source, declarations + "\n", line);
    }
    addHelpers(source, state);
    for (const std::string& name : state.functions) {
        const Function& function = functions.at(name);
        std::string signature = std::format("{} graph_function_{}(", typeName(function.size), function.name);
        for (std::size_t index = 0; index < function.inputs.size(); ++index) {
            signature += std::format("{}{} {}", index == 0 ? "" : ", ", typeName(function.inputs[index].size), function.inputs[index].name);
        }
        addLines(source, signature + ") {", function.json->line);
        for (const auto& [text, at] : function.code) {
            addLines(source, "    " + text, at);
        }
        addLines(source, "}\n\n", function.json->line);
    }
    for (const auto& [text, at] : state.fieldCode) {
        addLines(source, text, at);
    }
}

// Adds the lines of a text to the source, each from one line of the graph.
void MaterialGraphWriter::addLines(Source& source, std::string_view text, int line) const {
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t end = std::min(text.find('\n', start), text.size());
        if (end == text.size() && start == end && !text.empty()) {
            break;
        }
        source.text.append(text.substr(start, end - start)).push_back('\n');
        source.lines.push_back(line);
        start = end + 1;
    }
}

// Adds the helpers that a hook reads, each after the helpers it needs, then the helpers of each texture, which read the texture with the derivatives of the pixel or at its first level where a hook has no derivatives.
void MaterialGraphWriter::addHelpers(Source& source, const StageState& state) const {
    std::set<std::string> wanted = state.helpers;
    for (auto helper = kHelpers.rbegin(); helper != kHelpers.rend(); ++helper) {
        if (wanted.contains(std::string(helper->name))) {
            wanted.insert(helper->needs.begin(), helper->needs.end());
        }
    }
    const int line = top.output->json->line;
    for (const Helper& helper : kHelpers) {
        if (wanted.erase(std::string(helper.name)) != 0) {
            addLines(source, std::format("{}\n", helper.text), line);
        }
    }
    for (const std::string& name : wanted) {
        addLines(source, helperText(name) + "\n", line);
    }
}

// Declares the members of the uniform block of the material and the textures that the hook reads. Both hooks of a surface declare the block the same way, with every member that either hook reads, so they share one block, and the textures take the bindings of their names in order.
std::string MaterialGraphWriter::declareParameters(const StageState& state, const std::set<std::string>& used, bool properties) const {
    const bool post = state.context == Context::Post;
    std::string text;
    std::vector<const Parameter*> members;
    const bool readsBlock = std::ranges::any_of(state.parameters, [this](const std::string& name) { return !parameters.at(name).texture; });
    int binding = post ? 5 : 0;
    for (const auto& [name, parameter] : parameters) {
        if (parameter.texture) {
            if (state.parameters.contains(name)) {
                text += std::format("layout(binding={0}) uniform texture2D {1};\nlayout(binding={0}) uniform sampler {1}_sampler;\n", binding, name);
            }
            ++binding;
        } else if (readsBlock && used.contains(name)) {
            members.push_back(&parameter);
        }
    }
    if (members.empty()) {
        return text;
    }

    for (const Parameter* member : members) {
        std::string attributes;
        for (const auto& [key, value] : member->json->members) {
            if (key == "color" && value.kind == JsonValue::Kind::Boolean && value.boolean) {
                attributes += " color";
            } else if (key == "range" && value.items.size() == 2) {
                attributes += std::format(" range={},{}", value.items[0].number, value.items[1].number);
            } else if ((key == "unit" || key == "group") && value.kind == JsonValue::Kind::String) {
                attributes += std::format(" {}=\"{}\"", key, value.text);
            }
        }
        if (!attributes.empty() && properties) {
            text += std::format("@property {}{}\n", member->name, attributes);
        }
    }
    text += std::format("layout(binding={}) uniform graph_material {{\n", post ? 2 : 6);
    for (const Parameter* member : members) {
        text += std::format("    {} {};\n", typeName(member->size), member->name);
    }
    return text + "};\n";
}

// The variants of the output derive from the variants that the surface library declares for every program: a surface that moves the point it shows writes its depth in each of them, an unlit surface takes those that light nothing, a toon surface or hair lights through the layers in each lit one, and every surface leaves out the attributes of the mesh that its code never reads, which a renderer then leaves out of the mesh.
std::string MaterialGraphWriter::writeVariants(std::string_view code, const LibraryReader& readLibrary) {
    const Family& family = *top.output->family;
    if (family.variants == Variants::Library) {
        return "";
    }
    const std::optional<SourceFile> library = readLibrary(family.include);
    if (!library) {
        error(*top.output->json, std::format("The output \"{}\" includes \"{}\", which no include folder holds. Name the folder of the shader library of Haylen with \"--include\".", top.output->id, family.include));
        return "";
    }

    std::vector<std::string_view> unread;
    for (const Attribute& attribute : kAttributes) {
        if (std::ranges::none_of(attribute.words, [code](std::string_view word) { return code.find(word) != std::string_view::npos; })) {
            unread.push_back(attribute.feature);
        }
    }

    const JsonValue* inputs = top.output->json->find("inputs");
    const bool moves = family.name == "surface" && inputs != nullptr && inputs->find("position") != nullptr;
    std::string text = "\n";
    for (const SourceFile::Line& line : library->lines) {
        if (line.tag.size() < 3 || line.tag[0].text != "@variants" || line.tag[1].text != "*") {
            continue;
        }
        const auto start = static_cast<std::size_t>(line.tag[2].column - 1);
        const SourceFile::Word& last = line.tag.back();
        std::string groups = line.text.substr(start, static_cast<std::size_t>(last.column - 1) + last.text.size() - start);
        const std::size_t lit = groups.find("(lit)");
        if (family.variants == Variants::Unlit && lit != std::string::npos) {
            continue;
        }
        if (family.variants == Variants::Layered && lit != std::string::npos) {
            groups.replace(lit, 5, "(lit) (extensions)");
        }
        if (const std::optional<std::string> kept = writeGroups(VariantsParser::parse(groups).groups, unread)) {
            text += std::format("@variants surface3d{}{}\n", moves ? " (fragdepth)" : "", *kept);
        }
    }
    return text;
}

// The groups of a line of variants without the alternatives that take a feature the code never reads, or nothing for a line whose every variant takes one.
std::optional<std::string> MaterialGraphWriter::writeGroups(const std::vector<VariantsParser::Group>& groups, const std::vector<std::string_view>& unread) {
    std::string text;
    for (const VariantsParser::Group& group : groups) {
        std::string kept;
        for (const std::vector<std::string>& alternative : group.alternatives) {
            if (std::ranges::any_of(alternative, [&unread](const std::string& feature) { return std::ranges::find(unread, feature) != unread.end(); })) {
                continue;
            }
            kept += kept.empty() ? "" : "|";
            for (const std::string& feature : alternative) {
                kept += &feature == &alternative.front() ? feature : " " + feature;
            }
        }

        if (!kept.empty()) {
            text += std::format(" {}{}{}", group.optional ? '[' : '(', kept, group.optional ? ']' : ')');
        } else if (!group.optional) {
            return std::nullopt;
        }
    }
    return text;
}

// A node that both hooks reach reports each of its mistakes once.
void MaterialGraphWriter::error(const JsonValue& place, std::string message) {
    Diagnostic diagnostic{.file = file, .line = place.line, .column = place.column, .message = std::move(message)};
    if (std::ranges::find(errors, diagnostic) == errors.end()) {
        errors.push_back(std::move(diagnostic));
    }
}

const MaterialGraphWriter::Kind* MaterialGraphWriter::findKind(std::string_view name) {
    const auto found = std::ranges::find(kKinds, name, &Kind::name);
    return found == kKinds.end() ? nullptr : &*found;
}

const MaterialGraphWriter::Family* MaterialGraphWriter::findFamily(std::string_view name) {
    const auto found = std::ranges::find(kFamilies, name, &Family::name);
    return found == kFamilies.end() ? nullptr : &*found;
}

std::optional<int> MaterialGraphWriter::sizeOf(std::string_view type) {
    static constexpr std::array<std::string_view, 4> kTypes = {"float", "vec2", "vec3", "vec4"};
    const auto found = std::ranges::find(kTypes, type);
    return found == kTypes.end() ? std::nullopt : std::optional<int>(static_cast<int>(found - kTypes.begin()) + 1);
}

// The code of a kind in a context, with the object of the hook, the position and the normal of the world and the form of the texture reads of the context in place of their marks.
std::string MaterialGraphWriter::contextCode(const Kind& kind, Context context) {
    std::string code(context == Context::Post && !kind.post.empty() && !kind.image ? kind.post : kind.code);
    const std::string object = context == Context::Vertex ? "v" : context == Context::Post ? "p" : "f";
    const std::array<std::pair<std::string_view, std::string>, 4> marks = {{
        {"$", object},
        {"POINT", context == Context::Vertex  ? "v.world_position"
                  : context == Context::Field ? "point"
                                              : "f.world_position"},
        {"NORMAL", context == Context::Vertex ? "v.world_normal" : "f.face_normal"},
        {"LOD", context == Context::Vertex || context == Context::Field ? "_lod" : ""},
    }};
    for (const auto& [mark, replacement] : marks) {
        for (std::size_t at = code.find(mark); at != std::string::npos; at = code.find(mark, at + replacement.size())) {
            code.replace(at, mark.size(), replacement);
        }
    }
    return code;
}

// The helper of a texture, named `graph_<texture>_<helper>`, which reads the texture with the derivatives of the pixel, or at its first level for a name that ends with "_lod".
std::string MaterialGraphWriter::helperText(std::string_view name) {
    static constexpr std::array<std::string_view, 8> kSuffixes = {"_texture_lod", "_texture", "_blur_lod", "_blur", "_triplanar_lod", "_triplanar", "_stochastic", "_parallax"};
    const auto suffix = std::ranges::find_if(kSuffixes, [name](std::string_view candidate) { return name.ends_with(candidate); });
    const std::string_view kind = *suffix;
    const std::string texture(name.substr(6, name.size() - 6 - kind.size()));
    const bool lod = kind.ends_with("_lod");
    const std::string sampler = std::format("sampler2D({0}, {0}_sampler)", texture);
    const auto sample = [&](std::string_view place) { return lod ? std::format("textureLod({}, {}, 0.0)", sampler, place) : std::format("texture({}, {})", sampler, place); };
    const auto graded = [&](std::string_view place) { return std::format("textureGrad({}, {}, dx, dy)", sampler, place); };

    if (kind.starts_with("_texture")) {
        return std::format("vec4 {}(vec2 uv) {{\n    return {};\n}}\n", name, sample("uv"));
    }
    if (kind.starts_with("_blur")) {
        return std::format("// A blur of nine samples of the texture in the weights of a binomial filter, each a radius in pixels of the texture apart.\nvec4 {}(vec2 uv, float radius) {{\n    vec2 texel = radius / vec2(textureSize({}, 0));\n    vec4 sum = vec4(0.0);\n"
                           "    for (int y = -1; y <= 1; ++y) {{\n        for (int x = -1; x <= 1; ++x) {{\n            float weight = (2.0 - abs(float(x))) * (2.0 - abs(float(y)));\n            sum += {} * weight;\n        }}\n    }}\n    return sum / 16.0;\n}}\n",
                           name, sampler, sample("uv + vec2(float(x), float(y)) * texel"));
    }
    if (kind.starts_with("_triplanar")) {
        return std::format("// Projects the texture along the three axes of the world, a number of times over each meter, and blends the three by how much the normal faces each axis, the sharper the larger the sharpness.\nvec4 {}(vec3 point, vec3 normal, float scale, float sharpness) {{\n    vec3 weights = pow(abs(normal) + 1e-5, vec3(sharpness));\n"
                           "    weights /= weights.x + weights.y + weights.z;\n    vec3 scaled = point * scale;\n    return {} * weights.x + {} * weights.y + {} * weights.z;\n}}\n",
                           name, sample("scaled.zy"), sample("scaled.xz"), sample("scaled.xy"));
    }
    if (kind == "_stochastic") {
        return std::format("// Reads the texture with a random offset in each cell of a grid of triangles and blends the three cells around the point by their weights, so a texture that repeats shows no tiling.\nvec4 {}(vec2 uv) {{\n    vec2 dx = dFdx(uv);\n    vec2 dy = dFdy(uv);\n"
                           "    vec2 skewed = mat2(1.0, 0.0, -0.57735027, 1.15470054) * (uv * 3.46410162);\n    vec2 base = floor(skewed);\n    vec3 inner = vec3(fract(skewed), 0.0);\n    inner.z = 1.0 - inner.x - inner.y;\n    bool lower = inner.z > 0.0;\n"
                           "    vec3 weights = lower ? inner.zyx : vec3(-inner.z, 1.0 - inner.y, 1.0 - inner.x);\n    vec2 first = lower ? base : base + vec2(1.0, 1.0);\n    vec2 second = lower ? base + vec2(0.0, 1.0) : base + vec2(1.0, 0.0);\n    vec2 third = lower ? base + vec2(1.0, 0.0) : base + vec2(0.0, 1.0);\n"
                           "    return {} * weights.x + {} * weights.y + {} * weights.z;\n}}\n",
                           name, graded("uv + graph_hash3(vec3(first, 0.0)).xy"), graded("uv + graph_hash3(vec3(second, 0.0)).xy"), graded("uv + graph_hash3(vec3(third, 0.0)).xy"));
    }
    return std::format("// Moves the texture coordinates along the view into the heights of the red channel of the texture, 1 at the top, as deep as a number of texture units at a height of 0, through the steps of a march, so a flat surface shows the relief of its heights.\nvec2 {}(HaylenFragment f, vec2 uv, float depth) {{\n"
                       "    mat3 frame = haylen_tangent_frame(f, f.face_normal);\n    vec3 view = vec3(dot(frame[0], f.view_direction), dot(frame[1], f.view_direction), dot(frame[2], f.view_direction));\n    float layer = 1.0 / mix(32.0, 8.0, clamp(view.z, 0.0, 1.0));\n"
                       "    vec2 shift = vec2(view.x, -view.y) / max(view.z, 0.05) * depth * layer;\n    vec2 dx = dFdx(uv);\n    vec2 dy = dFdy(uv);\n    vec2 place = uv;\n    float level = 0.0;\n    float below = 1.0 - {}.r;\n"
                       "    for (int index = 0; index < 32; ++index) {{\n        if (level >= below) {{\n            break;\n        }}\n        place -= shift;\n        level += layer;\n        below = 1.0 - {}.r;\n    }}\n"
                       "    vec2 previous = place + shift;\n    float after = below - level;\n    float before = 1.0 - {}.r - level + layer;\n    return mix(place, previous, after / min(after - before, -1e-5));\n}}\n",
                       name, graded("place"), graded("place"), graded("previous"));
}

std::string_view MaterialGraphWriter::describe(Context context) {
    switch (context) {
    case Context::Vertex:
        return "the vertex stage, where the \"vertexOffset\" of the output runs";
    case Context::Fragment:
        return "the fragment stage of a surface";
    case Context::Post:
        return "a post material";
    case Context::Field:
        return "a field, which a march or a fog reads at many points of a pixel";
    }
    return {};
}

unsigned MaterialGraphWriter::maskOf(Context context) {
    switch (context) {
    case Context::Vertex:
        return kVertex;
    case Context::Fragment:
        return kFragment;
    case Context::Post:
        return kPost;
    case Context::Field:
        return kField;
    }
    return 0;
}

// Computes the value of a node from constant inputs with the arithmetic of 32-bit floats that the GPU runs.
MaterialGraphWriter::Value MaterialGraphWriter::fold(const Kind& kind, const std::vector<Value>& inputs, int size) {
    const auto at = [&inputs](std::size_t input, int component) { return inputs[input].size == 1 ? (*inputs[input].constant)[0] : (*inputs[input].constant)[static_cast<std::size_t>(component)]; };
    std::array<float, 4> numbers{};
    Value result{.size = kind.size == 0 ? size : kind.size};
    switch (kind.fold) {
    case Fold::Componentwise:
        for (int component = 0; component < size; ++component) {
            const float b = inputs.size() > 1 ? at(1, component) : 0.0F;
            const float c = inputs.size() > 2 ? at(2, component) : 0.0F;
            numbers[static_cast<std::size_t>(component)] = kind.component(at(0, component), b, c);
        }
        break;
    case Fold::Dot:
    case Fold::Length:
    case Fold::Distance:
        for (int component = 0; component < size; ++component) {
            const float a = at(0, component);
            const float b = kind.fold == Fold::Length ? a : at(1, component);
            const float difference = a - b;
            numbers[0] += kind.fold == Fold::Distance ? difference * difference : a * b;
        }
        numbers[0] = kind.fold == Fold::Dot ? numbers[0] : std::sqrt(numbers[0]);
        break;
    case Fold::Normalize: {
        float squared = 0.0F;
        for (int component = 0; component < size; ++component) {
            squared += at(0, component) * at(0, component);
        }
        const float length = std::sqrt(squared);
        for (int component = 0; component < size; ++component) {
            numbers[static_cast<std::size_t>(component)] = at(0, component) / length;
        }
        break;
    }
    case Fold::Cross:
        numbers = {at(0, 1) * at(1, 2) - at(0, 2) * at(1, 1), at(0, 2) * at(1, 0) - at(0, 0) * at(1, 2), at(0, 0) * at(1, 1) - at(0, 1) * at(1, 0), 0.0F};
        break;
    case Fold::Combine:
        for (std::size_t input = 0; input < inputs.size(); ++input) {
            numbers[input] = at(input, 0);
        }
        break;
    case Fold::None:
        break;
    }
    result.constant = numbers;
    return result;
}

std::string MaterialGraphWriter::literal(const Value& value) {
    if (value.size == 1) {
        return number((*value.constant)[0]);
    }
    std::string text = typeName(value.size) + "(";
    for (int component = 0; component < value.size; ++component) {
        text += (component == 0 ? "" : ", ") + number((*value.constant)[static_cast<std::size_t>(component)]);
    }
    return text + ")";
}

// Writes a float with the digits that give it back exactly, always as a float literal of GLSL.
std::string MaterialGraphWriter::number(float value) {
    std::string text = std::format("{}", value);
    if (text.find_first_of(".e") == std::string::npos) {
        text += ".0";
    }
    return text;
}

// The code of a value at a size, a single number filling every component.
std::string MaterialGraphWriter::cast(const Value& value, int size) {
    if (value.constant) {
        if (value.size == 1 && size > 1) {
            return std::format("{}({})", typeName(size), number((*value.constant)[0]));
        }
        return literal(value);
    }
    return value.size == 1 && size > 1 ? std::format("{}({})", typeName(size), value.code) : value.code;
}

std::string MaterialGraphWriter::typeName(int size) {
    return size == 1 ? "float" : std::format("vec{}", size);
}

} // namespace haylen::shaderc
