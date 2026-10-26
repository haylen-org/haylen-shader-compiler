#include "WorkFolder.hpp"

#include <cstdint>
#include <format>
#include <random>
#include <system_error>

namespace haylen::shaderc {

WorkFolder::WorkFolder() {
    std::random_device device;
    const std::uint64_t value = (static_cast<std::uint64_t>(device()) << 32) | device();
    path = std::filesystem::temp_directory_path() / std::format("haylen-shaderc-{:016x}", value);
    std::filesystem::create_directories(path);
}

WorkFolder::~WorkFolder() {
    std::error_code ignored;
    std::filesystem::remove_all(path, ignored);
}

} // namespace haylen::shaderc
