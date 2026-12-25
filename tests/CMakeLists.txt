include(GoogleTest)

add_executable(haylen-shaderc-tests
  CommandLineTest.cpp
  HaylenShadersTest.cpp
  HlslBytecodeTest.cpp
  LanguageTest.cpp
  MaterialGraphTest.cpp
  PackageWriterTest.cpp
  ReflectionTest.cpp
  SourceFileTest.cpp
  StageCacheTest.cpp
  TargetTest.cpp
  ToolProcessTest.cpp
  support/CompilerFixture.cpp
  support/DxilContainer.cpp
  support/Sha256.cpp
  support/SpirvModule.cpp
  support/TargetValidator.cpp
  support/TemporaryFolder.cpp
)
target_include_directories(haylen-shaderc-tests PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${PROJECT_SOURCE_DIR}/src")
# The tests check the GLSL targets with glslang, the WGSL target with the WGSL reader of Tint and the SPIR-V target with the validator of SPIRV-Tools, which Tint builds for its SPIR-V reader, and read the index of a package with zstd.
target_link_libraries(haylen-shaderc-tests PRIVATE haylen::shaderc glslang::glslang glslang::glslang-default-resource-limits tint_api dawn_utils_config SPIRV-Tools libzstd_static GTest::gtest_main)
target_compile_definitions(haylen-shaderc-tests PRIVATE HAYLEN_SHADERC_TEST_DATA="${CMAKE_CURRENT_LIST_DIR}/data" HAYLEN_SHADERC_VERSION="${PROJECT_VERSION}")
# The jobs of CI that check the HLSL with fxc each take one share of the stages, and the tests list the HLSL that they compiled and checked in the folder "lists" of the build.
set(HAYLEN_SHADERC_FXC_SHARE 1 CACHE STRING "Share of the HLSL stages that the tests check with fxc, from 1 to HAYLEN_SHADERC_FXC_SHARES")
set(HAYLEN_SHADERC_FXC_SHARES 1 CACHE STRING "Count of the shares that divide the HLSL stages")
target_compile_definitions(haylen-shaderc-tests PRIVATE HAYLEN_SHADERC_TEST_LISTS="${PROJECT_BINARY_DIR}/lists" HAYLEN_SHADERC_FXC_SHARE=${HAYLEN_SHADERC_FXC_SHARE} HAYLEN_SHADERC_FXC_SHARES=${HAYLEN_SHADERC_FXC_SHARES})
haylen_shaderc_enable_warnings(haylen-shaderc-tests)
# A test runs the program itself on a path outside the code page of the system.
target_compile_definitions(haylen-shaderc-tests PRIVATE HAYLEN_SHADERC_PROGRAM="$<TARGET_FILE:haylen-shaderc>")
add_dependencies(haylen-shaderc-tests haylen-shaderc)

# The scripts that act as the toolchain of Xcode run in the shell of POSIX, which Windows lacks.
if(UNIX)
  target_sources(haylen-shaderc-tests PRIVATE MetalToolchainTest.cpp)
endif()
haylen_shaderc_keep_dxc(haylen-shaderc-tests)
gtest_discover_tests(haylen-shaderc-tests DISCOVERY_MODE PRE_TEST)
