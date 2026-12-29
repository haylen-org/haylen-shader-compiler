#pragma once

#include <filesystem>

namespace haylen::shaderc {

// A temporary folder of its own for the files that the tools of one compilation read and write, which goes with it.
class WorkFolder {
  public:
    WorkFolder();
    ~WorkFolder();
    WorkFolder(const WorkFolder&) = delete;
    WorkFolder& operator=(const WorkFolder&) = delete;

    [[nodiscard]] const std::filesystem::path& getPath() const noexcept {
        return path;
    }

  private:
    std::filesystem::path path;
};

} // namespace haylen::shaderc
