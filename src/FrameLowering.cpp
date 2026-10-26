#include "FrameLowering.hpp"

#include <format>

namespace haylen::shaderc {

FrameLowering::Form FrameLowering::formOf(Package::Target target) noexcept {
    switch (target) {
    case Package::Target::Spirv:
        return Form::Combined;
    case Package::Target::Wgsl:
        return Form::External;
    default:
        return Form::Planes;
    }
}

// The conversion block holds the rows of the matrix that turns the luma, the chroma and 1 into red, green and blue, with the offsets of the range in their last column, and the count of the planes, 1 for a frame of one plane that holds its colors.
std::string FrameLowering::lower(const ShaderSource::Frame& frame, Form form) {
    const std::string& name = frame.name;
    const std::string function = std::format("vec4 haylen_frame_{}(sampler haylen_sampler, vec2 haylen_uv)", name);
    switch (form) {
    case Form::Combined:
        return std::format("layout(binding = {}) uniform sampler2D {}; {} {{ return textureLod({}, haylen_uv, 0.0); }}", frame.texture, name, function, name);
    case Form::External:
        return std::format("layout(binding = {}) uniform texture2D {}; {} {{ return textureLod(sampler2D({}, haylen_sampler), haylen_uv, 0.0); }}", frame.texture, name, function, name);
    case Form::Planes:
        break;
    }

    const std::string textures = std::format("layout(binding = {}) uniform texture2D {}; layout(binding = {}) uniform texture2D {}_chroma;", frame.texture, name, frame.chroma, name);
    const std::string block = std::format("layout(binding = {}) uniform {}_conversion {{ vec4 red; vec4 green; vec4 blue; int planes; }} {}_values;", frame.conversion, name, name);
    const std::string first = std::format("vec4 haylen_first = textureLod(sampler2D({}, haylen_sampler), haylen_uv, 0.0); if ({}_values.planes == 1) {{ return haylen_first; }}", name, name);
    const std::string color = std::format("vec4 haylen_color = vec4(haylen_first.r, textureLod(sampler2D({}_chroma, haylen_sampler), haylen_uv, 0.0).rg, 1.0);", name);
    const std::string converted = std::format("return vec4(dot({}_values.red, haylen_color), dot({}_values.green, haylen_color), dot({}_values.blue, haylen_color), 1.0);", name, name, name);
    return std::format("{} {} {} {{ {} {} {} }}", textures, block, function, first, color, converted);
}

} // namespace haylen::shaderc
