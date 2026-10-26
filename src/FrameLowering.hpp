#pragma once

#include <string>
#include <string_view>

#include "ShaderSource.hpp"
#include "haylen/shaderc/Package.hpp"

namespace haylen::shaderc {

// Lowers the stream frames of "textureFrame" to what the devices of each target bind: the Metal, HLSL and GLSL targets read the texture of the luma or of the single plane, the texture of the chroma and a conversion block, SPIR-V reads one combined image sampler, which the device makes with the conversion of the frame, and WGSL reads an external texture.
class FrameLowering {
  public:
    enum class Form { Planes, Combined, External };

    static constexpr std::string_view kType = "textureFrame";
    static constexpr std::string_view kRead = "haylen_sampleFrame";

    // The define that turns every read of a frame into a call of the function that samples it, which every stage that declares a frame compiles with.
    static constexpr std::string_view kReadDefine = "#define haylen_sampleFrame(frame, frameSampler, uv) haylen_frame_##frame(frameSampler, uv)\n";

    [[nodiscard]] static Form formOf(Package::Target target) noexcept;

    // The code that takes the place of the line that declares the frame: its declarations and the function that samples it at the base level, on one line, so every error of that code names the line of the declaration.
    [[nodiscard]] static std::string lower(const ShaderSource::Frame& frame, Form form);
};

} // namespace haylen::shaderc
