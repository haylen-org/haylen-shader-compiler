# Writes the header `SourceDigest.hpp` with the SHA-256 of everything that decides what the compiler writes: its sources, its build files and the pins and the patches of its dependencies, by their paths inside the repository. The build runs it with the folder of the repository in `SOURCE_DIR`, the header in `OUTPUT` and the files in `FILES`.
set(listing "")
foreach(file IN LISTS FILES)
  file(SHA256 "${SOURCE_DIR}/${file}" digest)
  string(APPEND listing "${file} ${digest}\n")
endforeach()
string(SHA256 digest "${listing}")
file(CONFIGURE OUTPUT "${OUTPUT}" CONTENT [=[
#pragma once

#include <string_view>

namespace haylen::shaderc {

// The digest of the sources of this compiler, which the entries of `StageCache` hold, so another compiler never reads them.
class SourceDigest {
  public:
    static constexpr std::string_view kValue = "@digest@";
};

} // namespace haylen::shaderc
]=] @ONLY)
