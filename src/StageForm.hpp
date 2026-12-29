#pragma once

#include <compare>
#include <cstddef>
#include <cstdint>

#include "FrameLowering.hpp"

namespace haylen::shaderc {

// Everything that a stage of the source compiles with, so the variants and the targets that give a stage the same form share its compilation: the bits of the features whose defines or constants its code names, the bits of the constants of features and of switches that it keeps as specialization constants, whose values `features` leaves out, the bits of its requirements, whether it compiles with `HAYLEN_STORAGE_BUFFERS` and with every "continue" and "return" inside a loop rewritten, and the form of its stream frames.
struct StageForm {
    std::size_t stage = 0;
    std::uint64_t features = 0;
    std::uint64_t specialized = 0;
    unsigned requirements = 0;
    bool storage = false;
    bool rewritesLoops = false;
    FrameLowering::Form frames = FrameLowering::Form::Planes;

    friend auto operator<=>(const StageForm&, const StageForm&) = default;
};

} // namespace haylen::shaderc
