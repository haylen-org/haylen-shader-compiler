# The package writer and reader compress the index and the chunks of a package with zstd.
CPMAddPackage(
  NAME zstd
  URL "https://github.com/facebook/zstd/archive/refs/tags/v1.5.7.tar.gz"
  URL_HASH SHA256=37d7284556b20954e56e1ca85b80226768902e2edabd3b649e9e72c0c9012ee3
  SOURCE_SUBDIR build/cmake
  OPTIONS
    "ZSTD_BUILD_PROGRAMS OFF"
    "ZSTD_BUILD_TESTS OFF"
    "ZSTD_BUILD_SHARED OFF"
    "ZSTD_BUILD_STATIC ON"
    "ZSTD_BUILD_COMPRESSION ON"
    "ZSTD_BUILD_DICTBUILDER OFF"
    "ZSTD_LEGACY_SUPPORT OFF"
    "ZSTD_MULTITHREAD_SUPPORT OFF"
  EXCLUDE_FROM_ALL YES
  SYSTEM YES
)
haylen_shaderc_disable_warnings(libzstd_static)

# The glslang library compiles the stages of the shader language into SPIR-V. The reflection runs the optimizer of SPIRV-Tools that Tint builds, not the one of glslang, so glslang builds without SPIRV-Tools, its HLSL front end and its tools.
CPMAddPackage(
  NAME glslang
  URL "https://github.com/KhronosGroup/glslang/archive/refs/tags/16.6.0.tar.gz"
  URL_HASH SHA256=9c09b901149c729df745057dafa815278aaa101b84d2b6e14f16a42de52f97f2
  OPTIONS "ENABLE_OPT OFF" "ENABLE_HLSL OFF" "ENABLE_GLSLANG_BINARIES OFF" "ENABLE_GLSLANG_JS OFF" "GLSLANG_TESTS OFF" "GLSLANG_ENABLE_INSTALL OFF" "BUILD_EXTERNAL OFF" "ENABLE_PCH OFF"
  EXCLUDE_FROM_ALL YES
  SYSTEM YES
)
haylen_shaderc_disable_folder_warnings("${glslang_SOURCE_DIR}")

# SPIRV-Cross reflects the SPIR-V of every stage and translates it into the Metal Shading Language, HLSL and GLSL.
CPMAddPackage(
  NAME spirv_cross
  URL "https://github.com/KhronosGroup/SPIRV-Cross/archive/refs/tags/vulkan-sdk-1.4.363.0.tar.gz"
  URL_HASH SHA256=f708982e88b763ef5b0394ed468fc2c3628f68cdab89f2e7a946cd628c04e721
  OPTIONS "SPIRV_CROSS_ENABLE_TESTS OFF" "SPIRV_CROSS_CLI OFF" "SPIRV_CROSS_SHARED OFF" "SPIRV_CROSS_STATIC ON" "SPIRV_CROSS_ENABLE_GLSL ON" "SPIRV_CROSS_ENABLE_HLSL ON" "SPIRV_CROSS_ENABLE_MSL ON" "SPIRV_CROSS_ENABLE_REFLECT ON" "SPIRV_CROSS_ENABLE_CPP OFF" "SPIRV_CROSS_ENABLE_C_API OFF" "SPIRV_CROSS_ENABLE_UTIL OFF" "SPIRV_CROSS_SKIP_INSTALL ON"
  EXCLUDE_FROM_ALL YES
  SYSTEM YES
)
haylen_shaderc_disable_folder_warnings("${spirv_cross_SOURCE_DIR}")

# Tint of the Dawn project reads SPIR-V and writes WGSL. Dawn is pinned to its latest release, and its own script fetches the sources it depends on. Only the library of Tint builds, with the SPIR-V reader and the WGSL reader and writer, while every backend, sample, test and tool of Dawn stays off.
CPMAddPackage(
  NAME dawn
  URL "https://github.com/google/dawn/archive/refs/tags/v20261030.184100.tar.gz"
  URL_HASH SHA256=280de486f70ba322c09ecba0b8044d47d87cb78cb9117eb5de1ba01ca1368a5d
  OPTIONS
    "DAWN_FETCH_DEPENDENCIES ON"
    "DAWN_BUILD_SAMPLES OFF"
    "DAWN_BUILD_TESTS OFF"
    "DAWN_BUILD_PROTOBUF OFF"
    "DAWN_BUILD_NODE_BINDINGS OFF"
    "DAWN_ENABLE_METAL OFF"
    "DAWN_ENABLE_VULKAN OFF"
    "DAWN_ENABLE_NULL OFF"
    "DAWN_ENABLE_DESKTOP_GL OFF"
    "DAWN_ENABLE_OPENGLES OFF"
    "DAWN_ENABLE_D3D11 OFF"
    "DAWN_ENABLE_D3D12 OFF"
    "DAWN_USE_GLFW OFF"
    "DAWN_USE_X11 OFF"
    "DAWN_USE_WAYLAND OFF"
    "TINT_BUILD_TESTS OFF"
    "TINT_BUILD_CMD_TOOLS OFF"
    "TINT_BUILD_SPV_READER ON"
    "TINT_BUILD_WGSL_READER ON"
    "TINT_BUILD_WGSL_WRITER ON"
    "TINT_BUILD_GLSL_WRITER OFF"
    "TINT_BUILD_GLSL_VALIDATOR OFF"
    "TINT_BUILD_HLSL_WRITER OFF"
    "TINT_BUILD_MSL_WRITER OFF"
    "TINT_BUILD_SPV_WRITER OFF"
    "TINT_BUILD_NULL_WRITER OFF"
  EXCLUDE_FROM_ALL YES
  SYSTEM YES
)
haylen_shaderc_disable_folder_warnings("${dawn_SOURCE_DIR}")

if(HAYLEN_SHADERC_BUILD_TESTS)
  CPMAddPackage(
    NAME googletest
    URL "https://github.com/google/googletest/archive/refs/tags/v1.18.0.tar.gz"
    URL_HASH SHA256=6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5
    OPTIONS "BUILD_GMOCK OFF" "INSTALL_GTEST OFF" "gtest_force_shared_crt ON"
    EXCLUDE_FROM_ALL YES
    SYSTEM YES
  )
  haylen_shaderc_disable_folder_warnings("${googletest_SOURCE_DIR}")
endif()
