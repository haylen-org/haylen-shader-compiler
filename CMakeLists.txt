cmake_minimum_required(VERSION 3.28...4.5)

file(READ "${CMAKE_CURRENT_LIST_DIR}/VERSION" HAYLEN_SHADERC_VERSION)
string(STRIP "${HAYLEN_SHADERC_VERSION}" HAYLEN_SHADERC_VERSION)

project(haylen-shader-compiler VERSION ${HAYLEN_SHADERC_VERSION} LANGUAGES C CXX)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(HAYLEN_SHADERC_BUILD_TESTS "Build the tests of the shader compiler." ${PROJECT_IS_TOP_LEVEL})

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}/cmake")

include(cpm)
include(haylen-shaderc-warnings)
include(haylen-shaderc-dependencies)

find_package(Threads REQUIRED)

add_library(haylen-shaderc-library STATIC
  src/CommandLine.cpp
  src/CompileError.cpp
  src/ByteReader.cpp
  src/ByteWriter.cpp
  src/AttributeFinder.cpp
  src/CodeText.cpp
  src/Compiler.cpp
  src/ControlFlow.cpp
  src/DeclarationChecker.cpp
  src/DeclarationCodec.cpp
  src/DeclarationReader.cpp
  src/Diagnostic.cpp
  src/DxilCompiler.cpp
  src/FrameLowering.cpp
  src/GlslTranslator.cpp
  src/GlslangLog.cpp
  src/HlslBytecodeCompiler.cpp
  src/HalfFloats.cpp
  src/HlslTranslator.cpp
  src/JsonParser.cpp
  src/LayoutPool.cpp
  src/LocationAssigner.cpp
  src/LoopRewriter.cpp
  src/MaterialGraphWriter.cpp
  src/MetalLibraryCompiler.cpp
  src/MetalTranslator.cpp
  src/Names.cpp
  src/Package.cpp
  src/PackageReader.cpp
  src/PackageWriter.cpp
  src/PackedCode.cpp
  src/PathText.cpp
  src/PortTranslator.cpp
  src/Preprocessor.cpp
  src/ProgramBuilder.cpp
  src/ProgramLinker.cpp
  src/ReadFinder.cpp
  src/Reflector.cpp
  src/ShaderSource.cpp
  src/SourceFile.cpp
  src/SourcePool.cpp
  src/SpirvGraph.cpp
  src/SpirvLines.cpp
  src/SpirvPatcher.cpp
  src/SpirvTranslator.cpp
  src/StageCache.cpp
  src/StageCode.cpp
  src/StageCompiler.cpp
  src/StageFormChooser.cpp
  src/StageMaker.cpp
  src/StagePool.cpp
  src/StageText.cpp
  src/TagChecker.cpp
  src/TargetBindings.cpp
  src/ThreadPool.cpp
  src/ToolProcess.cpp
  src/Translation.cpp
  src/TranslationPool.cpp
  src/VariantExpander.cpp
  src/VariantsParser.cpp
  src/VaryingPacker.cpp
  src/WgslTranslator.cpp
  src/WorkFolder.cpp
)
add_library(haylen::shaderc ALIAS haylen-shaderc-library)
target_include_directories(haylen-shaderc-library PUBLIC "${CMAKE_CURRENT_LIST_DIR}/include" PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src")
# The headers of Tint include the utilities of Dawn, which read the definitions of their build configuration.
target_link_libraries(haylen-shaderc-library PRIVATE glslang::glslang glslang::glslang-default-resource-limits spirv-cross-core spirv-cross-glsl spirv-cross-hlsl spirv-cross-msl tint_api dawn_utils_config SPIRV-Tools-opt libzstd_static dxc::dxcompiler Threads::Threads)
target_compile_definitions(haylen-shaderc-library PRIVATE HAYLEN_SHADERC_VERSION="${PROJECT_VERSION}")
haylen_shaderc_enable_warnings(haylen-shaderc-library)

# The entries of the stage cache hold the digest of the sources of the compiler that wrote them.
file(GLOB_RECURSE HAYLEN_SHADERC_DIGESTED RELATIVE "${CMAKE_CURRENT_LIST_DIR}" CONFIGURE_DEPENDS "src/*" "include/*" "cmake/*")
list(APPEND HAYLEN_SHADERC_DIGESTED CMakeLists.txt VERSION)
set(HAYLEN_SHADERC_DIGEST "${CMAKE_CURRENT_BINARY_DIR}/generated/SourceDigest.hpp")
add_custom_command(
  OUTPUT "${HAYLEN_SHADERC_DIGEST}"
  COMMAND "${CMAKE_COMMAND}" "-DSOURCE_DIR=${CMAKE_CURRENT_LIST_DIR}" "-DOUTPUT=${HAYLEN_SHADERC_DIGEST}" "-DFILES=${HAYLEN_SHADERC_DIGESTED}" -P "${CMAKE_CURRENT_LIST_DIR}/cmake/haylen-shaderc-digest.cmake"
  DEPENDS ${HAYLEN_SHADERC_DIGESTED}
  COMMENT "Taking the digest of the sources"
  VERBATIM
)
target_sources(haylen-shaderc-library PRIVATE "${HAYLEN_SHADERC_DIGEST}")
target_include_directories(haylen-shaderc-library PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

# Every executable that compiles shaders keeps the library of DXC next to itself and finds it there.
function(haylen_shaderc_keep_dxc target)
  add_custom_command(TARGET ${target} POST_BUILD COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${HAYLEN_SHADERC_DXC_LIBRARY}" "$<TARGET_FILE_DIR:${target}>")
  if(APPLE)
    set_target_properties(${target} PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "@loader_path")
  elseif(UNIX)
    set_target_properties(${target} PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN")
  endif()
endfunction()

add_executable(haylen-shaderc tools/Main.cpp)
target_link_libraries(haylen-shaderc PRIVATE haylen::shaderc)
haylen_shaderc_enable_warnings(haylen-shaderc)
haylen_shaderc_keep_dxc(haylen-shaderc)
# The manifest gives the program UTF-8 as its code page, so its arguments hold every path of Windows.
if(WIN32)
  target_sources(haylen-shaderc PRIVATE tools/haylen-shaderc.manifest)
endif()

if(HAYLEN_SHADERC_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
