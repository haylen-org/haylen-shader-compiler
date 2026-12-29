# A patched package keeps its sources in the folder of a key of the hash of its archive and the contents of its patches, so an edited patch reaches every checkout.
function(haylen_shaderc_patched_package_key variable archive_hash)
  set(contents "${archive_hash}")
  foreach(patch IN LISTS ARGN)
    file(SHA256 "${patch}" patch_hash)
    string(APPEND contents ";${patch_hash}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${patch}")
  endforeach()
  string(SHA256 key "${contents}")
  string(SUBSTRING "${key}" 0 16 key)
  set(${variable} "${key}" PARENT_SCOPE)
endfunction()

# Windows machines often put the patch of Strawberry Perl first on the path, an old version that fails on some patches, so the patches of dependencies take the patch that Git for Windows installs next to it, which CPM finds only when the path holds no other.
if(CMAKE_HOST_WIN32 AND NOT PATCH_EXECUTABLE)
  find_package(Git QUIET)
  if(GIT_EXECUTABLE)
    get_filename_component(haylen_shaderc_git_folder "${GIT_EXECUTABLE}" DIRECTORY)
    find_program(PATCH_EXECUTABLE patch HINTS "${haylen_shaderc_git_folder}/../usr/bin" "${haylen_shaderc_git_folder}/../../usr/bin" NO_DEFAULT_PATH)
  endif()
endif()

# The package writer and reader compress the index, the dictionaries and the chunks of a package with zstd, whose dictionary builder trains the dictionaries.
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
    "ZSTD_BUILD_DICTBUILDER ON"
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

# SPIRV-Cross reflects the SPIR-V of every stage and translates it into the Metal Shading Language, HLSL and GLSL. Its patch casts the view index of a pass of two views to the uint of the multiview extension of OpenGL, which its GLSL writer reads as the int of Vulkan, so a stage that stores the view index in an int compiles on OpenGL and OpenGL ES.
set(spirv_cross_patches "${CMAKE_CURRENT_LIST_DIR}/patches/spirv-cross-view-index.patch")
set(spirv_cross_hash f708982e88b763ef5b0394ed468fc2c3628f68cdab89f2e7a946cd628c04e721)
haylen_shaderc_patched_package_key(spirv_cross_cache_key ${spirv_cross_hash} ${spirv_cross_patches})
CPMAddPackage(
  NAME spirv_cross
  URL "https://github.com/KhronosGroup/SPIRV-Cross/archive/refs/tags/vulkan-sdk-1.4.363.0.tar.gz"
  URL_HASH SHA256=${spirv_cross_hash}
  PATCHES ${spirv_cross_patches}
  CUSTOM_CACHE_KEY ${spirv_cross_cache_key}
  OPTIONS "SPIRV_CROSS_ENABLE_TESTS OFF" "SPIRV_CROSS_CLI OFF" "SPIRV_CROSS_SHARED OFF" "SPIRV_CROSS_STATIC ON" "SPIRV_CROSS_ENABLE_GLSL ON" "SPIRV_CROSS_ENABLE_HLSL ON" "SPIRV_CROSS_ENABLE_MSL ON" "SPIRV_CROSS_ENABLE_REFLECT ON" "SPIRV_CROSS_ENABLE_CPP OFF" "SPIRV_CROSS_ENABLE_C_API OFF" "SPIRV_CROSS_ENABLE_UTIL OFF" "SPIRV_CROSS_SKIP_INSTALL ON"
  EXCLUDE_FROM_ALL YES
  SYSTEM YES
)
haylen_shaderc_disable_folder_warnings("${spirv_cross_SOURCE_DIR}")

# Abseil, which Tint links, takes the runtime of MSVC from an option of its own instead of the one of the project, so it follows the project here.
set(HAYLEN_SHADERC_ABSEIL_STATIC_RUNTIME OFF)
if(CMAKE_MSVC_RUNTIME_LIBRARY AND NOT CMAKE_MSVC_RUNTIME_LIBRARY MATCHES "DLL$")
  set(HAYLEN_SHADERC_ABSEIL_STATIC_RUNTIME ON)
endif()

# Tint of the Dawn project reads SPIR-V and writes WGSL. Dawn is pinned to its latest release, and its own script fetches the sources it depends on. Only the library of Tint builds, with the SPIR-V reader and the WGSL reader and writer, while every backend, sample, test and tool of Dawn stays off.
CPMAddPackage(
  NAME dawn
  URL "https://github.com/google/dawn/archive/refs/tags/v20261030.184100.tar.gz"
  URL_HASH SHA256=280de486f70ba322c09ecba0b8044d47d87cb78cb9117eb5de1ba01ca1368a5d
  OPTIONS
    "DAWN_FETCH_DEPENDENCIES ON"
    "ABSL_MSVC_STATIC_RUNTIME ${HAYLEN_SHADERC_ABSEIL_STATIC_RUNTIME}"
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

# DXC compiles the HLSL of the target "dxil" into DXIL and signs every container with the validator it holds. Its LLVM sets compile options for every target of the project that adds it, so it builds as a project of its own with the parameters that its repository gives builds on every system, without its tests, its SPIR-V back end and the generation of its sources, which its repository holds, and with the version that its source names. Only its library "dxcompiler" builds, which is shared on every system, so the compiler links it and keeps it next to its executable.
CPMAddPackage(
  NAME dxc
  URL "https://github.com/microsoft/DirectXShaderCompiler/archive/refs/tags/v1.10.2611.tar.gz"
  URL_HASH SHA256=52fa48dad10bed4e995ff78d1336a6497501b5e8c219bf91e968207d65dbee99
  DOWNLOAD_ONLY YES
)
include(ExternalProject)
set(HAYLEN_SHADERC_DXC_TREE "${CMAKE_BINARY_DIR}/dxc")
get_property(HAYLEN_SHADERC_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(HAYLEN_SHADERC_MULTI_CONFIG)
  set(HAYLEN_SHADERC_DXC_OUTPUT "${HAYLEN_SHADERC_DXC_TREE}/Release")
else()
  set(HAYLEN_SHADERC_DXC_OUTPUT "${HAYLEN_SHADERC_DXC_TREE}")
endif()
if(WIN32)
  set(HAYLEN_SHADERC_DXC_LIBRARY "${HAYLEN_SHADERC_DXC_OUTPUT}/bin/dxcompiler.dll")
  set(HAYLEN_SHADERC_DXC_IMPORT "${HAYLEN_SHADERC_DXC_OUTPUT}/lib/dxcompiler.lib")
else()
  set(HAYLEN_SHADERC_DXC_LIBRARY "${HAYLEN_SHADERC_DXC_OUTPUT}/lib/${CMAKE_SHARED_LIBRARY_PREFIX}dxcompiler${CMAKE_SHARED_LIBRARY_SUFFIX}")
  set(HAYLEN_SHADERC_DXC_IMPORT "")
endif()
# The library of DXC takes the C++ runtime of the compiler: the runtime of MSVC that the compiler links, which the project of DXC reads from its own variable, and the linker flags of shared libraries, which carry the C++ runtime of Linux into the library.
if(CMAKE_MSVC_RUNTIME_LIBRARY STREQUAL "MultiThreaded")
  set(HAYLEN_SHADERC_DXC_RUNTIME MT)
else()
  set(HAYLEN_SHADERC_DXC_RUNTIME MD)
endif()
# Windows gives DXC the headers of Direct3D in its SDK, and the other systems take them from DirectX-Headers at the commit that DXC pins. The project of DXC always builds its SPIR-V code generation off Windows, which needs SPIRV-Headers and SPIRV-Tools at the commits that DXC pins as well.
set(HAYLEN_SHADERC_DXC_SOURCES "")
if(NOT WIN32)
  CPMAddPackage(
    NAME directx_headers
    URL "https://github.com/microsoft/DirectX-Headers/archive/980971e835876dc0cde415e8f9bc646e64667bf7.tar.gz"
    URL_HASH SHA256=b5a4b6d8806ff7f29f19879f83d015dbe8740676d4ca0b48647a789cc7773c4e
    DOWNLOAD_ONLY YES
  )
  CPMAddPackage(
    NAME dxc_spirv_headers
    URL "https://github.com/KhronosGroup/SPIRV-Headers/archive/fb1379425b16e58dcbdda7be0f8604a7f5cdce78.tar.gz"
    URL_HASH SHA256=392a1bdee677e72186fa1bebca50231bc66a3c266ea3288a8aec5f2ff61e0074
    DOWNLOAD_ONLY YES
  )
  CPMAddPackage(
    NAME dxc_spirv_tools
    URL "https://github.com/KhronosGroup/SPIRV-Tools/archive/340b4c41f92610d914abbf3754ba2354856a580f.tar.gz"
    URL_HASH SHA256=ce7f4ac10730bd3efe0df201dcb0a2c7b058aef5342f1cbce9b704833cc78859
    DOWNLOAD_ONLY YES
  )
  set(HAYLEN_SHADERC_DXC_SOURCES
    "-DDIRECTX_HEADER_INCLUDE_DIR=${directx_headers_SOURCE_DIR}/include"
    "-DDXC_SPIRV_HEADERS_DIR=${dxc_spirv_headers_SOURCE_DIR}"
    "-DDXC_SPIRV_TOOLS_DIR=${dxc_spirv_tools_SOURCE_DIR}"
  )
endif()
# A list in the arguments of the project of DXC, such as the architectures of a universal build of macOS, keeps its items apart with a separator that no value holds.
string(REPLACE ";" "|" HAYLEN_SHADERC_DXC_ARCHITECTURES "${CMAKE_OSX_ARCHITECTURES}")
ExternalProject_Add(dxc-build
  SOURCE_DIR "${dxc_SOURCE_DIR}"
  BINARY_DIR "${HAYLEN_SHADERC_DXC_TREE}"
  LIST_SEPARATOR "|"
  CMAKE_ARGS
    -C "${dxc_SOURCE_DIR}/cmake/caches/PredefinedParams.cmake"
    -DCMAKE_BUILD_TYPE=Release
    "-DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}"
    "-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
    "-DCMAKE_OSX_ARCHITECTURES=${HAYLEN_SHADERC_DXC_ARCHITECTURES}"
    "-DCMAKE_OSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}"
    "-DCMAKE_SHARED_LINKER_FLAGS=${CMAKE_SHARED_LINKER_FLAGS}"
    "-DLLVM_USE_CRT_RELEASE=${HAYLEN_SHADERC_DXC_RUNTIME}"
    # Unless a format is named, the project of DXC writes the debug information of all its release objects into one database with MSVC, and no compiler cache keeps such an object, so the format here is the one that stays inside each object.
    -DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded
    -DHLSL_INCLUDE_TESTS=OFF
    -DLLVM_INCLUDE_TESTS=OFF
    -DCLANG_INCLUDE_TESTS=OFF
    -DSPIRV_BUILD_TESTS=OFF
    -DENABLE_SPIRV_CODEGEN=OFF
    -DHLSL_DISABLE_SOURCE_GENERATION=ON
    -DHLSL_ENABLE_FIXED_VER=ON
    ${HAYLEN_SHADERC_DXC_SOURCES}
  BUILD_COMMAND "${CMAKE_COMMAND}" --build "${HAYLEN_SHADERC_DXC_TREE}" --config Release --target dxcompiler
  INSTALL_COMMAND ""
  BUILD_BYPRODUCTS "${HAYLEN_SHADERC_DXC_LIBRARY}" ${HAYLEN_SHADERC_DXC_IMPORT}
)
add_library(dxc::dxcompiler SHARED IMPORTED)
set_target_properties(dxc::dxcompiler PROPERTIES IMPORTED_LOCATION "${HAYLEN_SHADERC_DXC_LIBRARY}" INTERFACE_INCLUDE_DIRECTORIES "${dxc_SOURCE_DIR}/include")
if(WIN32)
  set_target_properties(dxc::dxcompiler PROPERTIES IMPORTED_IMPLIB "${HAYLEN_SHADERC_DXC_IMPORT}")
endif()
add_dependencies(dxc::dxcompiler dxc-build)
