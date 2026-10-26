# 🧭 Haylen Shader Compiler — project guide

The Haylen Shader Compiler turns one source of the Haylen shader language into a Haylen shader package with the code of every graphics API that the [Haylen](https://github.com/haylen-org/haylen) engine draws through, plus the reflection a renderer needs to bind it. It is a C++20 CMake project with a library, `haylen::shaderc`, and a command line tool, `haylen-shaderc`. Haylen compiles the shaders of the engine and of every app with it, and app developers download it prebuilt from the releases of this repository.

This file is binding for every change. It describes the project as it is and the rules every change follows, so read it before working and follow it exactly. When a rule or a design decision changes, update this file in the same change and describe the new state in the present tense.

## Core principles

- No shortcuts, hacks, silent fallbacks, dead or obsolete code, compatibility paths for earlier versions of the language or the format, or speculative abstractions. Fix root causes, implement the intended design directly and remove what a change supersedes.
- Only change what makes sense to change. Do not add code, tests, comments or files just to show work, and do not guard against situations that cannot happen.
- A change is finished only when it is implemented, tested and documented in `docs/language.md`, `docs/format.md` or `README.md`.
- The same source and the same options always give the same bytes, whatever the number of threads and the order they finish in.
- Every error the compiler reports names the file, the line and the column where it is, also inside included files and pasted blocks, and says in a full sentence what is wrong and what is expected.
- Code, comments and documentation are written in English.
- Never mention other engines, shader tools or their projects anywhere in the repository, not even as a comparison or an inspiration. The libraries the compiler links (glslang, SPIRV-Cross, Tint of the Dawn project, SPIRV-Tools, zstd and GoogleTest) are named where the build and the docs depend on them.
- The repository never records its own history. Code, comments and docs describe what exists now, without earlier names, earlier designs or dated change notes. Git holds the history.
- The compiler is free for personal and commercial work, forever, under the MIT License of `LICENSE`, and every contribution becomes part of it under the same license.

## What it does

- **The language.** The Haylen shader language is GLSL 4.50 in the dialect that SPIR-V compilers read, with separate `texture2D` and `sampler` objects and a `layout(binding=N)` on every uniform block, storage buffer, texture and sampler. Tags split one file into stages (`@vs`, `@fs` and `@end`), pair them into programs (`@program`), declare the features and the variants of programs (`@feature` and `@variants`), share code (`@block` and `@include_block`), include files (`@include`), describe textures and samplers (`@sample_type` and `@sampler_type`) and describe members of uniform blocks and textures for the tools of materials (`@property`). Inputs and outputs take their locations by themselves and fragment inputs find their vertex outputs by name. Storage buffers are read-only, take the std430 layout and are declared inside `#ifdef HAYLEN_STORAGE_BUFFERS`, which every target but `glsl300es` compiles with, so a stage keeps other code for the devices without them, and a program whose stages never name the define compiles once for every target. The language leaves out what a renderer never reads, such as written storage buffers, storage images and push constants, and reports them as errors. The file `docs/language.md` describes it completely.
- **The targets.** Every program compiles for nine targets in a fixed order: `msl-macos`, `msl-ios` and `msl-ios-simulator` (Metal Shading Language 2.0), `hlsl5` (shader model 5.0), `glsl430`, `glsl300es` (GLSL ES 3.00, GLSL ES 3.10 for a program that declares a multisampled texture and GLSL ES 3.20 for one that declares a cube array texture, which GLSL ES 3.00 lacks, without storage buffers), `glsl310es` (GLSL ES 3.10, or GLSL ES 3.20 with a cube array texture, with storage buffers), `wgsl` and `spirv` (SPIR-V 1.0 for Vulkan 1.1). Every stage compiles to SPIR-V with glslang first, SPIRV-Cross translates it into Metal, HLSL and GLSL, Tint translates it into WGSL, and the `spirv` target keeps the module of glslang with the bindings of Vulkan. The bindings, the clip space and the derivatives of each target are the same contract that the GPU devices of Haylen read, as the table of targets in `docs/language.md` gives them. The `glsl300es` target fails a program whose fragment inputs take more than the 15 rows that OpenGL ES 3.0 and WebGL2 guarantee, counted by the packing rules of GLSL ES 3.00 in `VaryingPacker`.
- **The package.** A Haylen shader package is binary: a header with the magic `haylensh` and the format version, an index compressed with zstd that holds the features, the properties, every distinct reflection once (attributes, uniform blocks laid out in std140 with the members that each stage reads once the optimizer of SPIR-V left out the code that changes no output, storage buffers laid out in std430, textures, samplers, texture and sampler pairs and color outputs), every distinct entry point and binding of a target once, and every program with its key and the stage sources, reflection and interface of each target, and chunks compressed with zstd one by one that hold every distinct stage code once, at most 16 of one target each, in the order of the smallest key of the programs that use them, with the Metal library of each Metal code that `--metal-library` asks for. A renderer reads the index alone and decodes only the chunks of the programs it makes. The file `docs/format.md` describes it byte by byte. The package is written to a temporary file next to the output that replaces the output at once, so a reader never sees half a package.
- **Variants.** A source declares features with `@feature`, each a name for a set of defines, and the variants of its programs with `@variants` and groups of features, so every variant has the name of its program and the features it picks and a key with one bit for each of its features. A `@variants` tag with the program `*` gives its variants to every program without its own, which is how a library such as the material library of Haylen declares the variants of the programs that include it.
- **Ports.** The options `--port-from <target>` and `--port-command <argument>...` run the shader tool of a port of Haylen once for every distinct code of a target, with the file of the code and the file to write, and give every program the target `port` with the code it wrote, so a port never edits a package.
- **Metal libraries.** The option `--metal-library <target>=<sdk>,<triple>` compiles every source of a Metal target into a Metal library with the toolchain of Xcode and stores it next to its source, so a Metal device loads the library instead of compiling the code.
- **Parallel work.** Programs and their translations compile on a fixed pool of threads, and each result keeps its own place, so the order of the package never depends on the threads.

## How Haylen uses it

- Haylen pins the compiler in `engine/cmake/haylen-shader-compiler.json` of its repository to a release, the commit of that release, the SHA-256 of the source archive of that commit and the SHA-256 of the archive of every platform. Its script `engine/cmake/haylen-shader-compiler.cmake` downloads the binary of the release for the system and processor of the machine, checks it, and builds the compiler from the checked source of the commit only on a machine the release ships no binary for.
- A change to the language or the package format lands here first, in the rebuilt release `1.0.0`, and reaches Haylen with a new pin. The format version of `Package::kVersion` changes whenever the package changes in a way an older reader cannot read, and the readers of Haylen accept only the version they know.
- The folder `tests/data/engine/` holds a copy of the shaders of the Haylen engine (`engine/shaders/` with its `include/haylen/` library and its `3d/` shaders), which declare their variants, and `tests/data/samples/` holds a copy of the shaders of the Haylen samples. The tests compile every one of them for every target and check the results with real compilers and validators, so a change that breaks a shader of Haylen fails here. Refresh the copies from Haylen when its shaders change.

## Repository layout

```text
CMakeLists.txt            The project: the library haylen-shaderc-library (alias haylen::shaderc), the executable haylen-shaderc and the tests.
VERSION                   The version of the compiler, which "haylen-shaderc --version" prints and every release tag carries.
cmake/                    CPM, the pinned dependencies with the hashes of their archives, and the warnings of the project.
include/haylen/shaderc/   The public API: Compiler, Package, PackageWriter, PackageReader, CommandLine, CompileError and Diagnostic.
src/                      The implementation: the source files and their tags (SourceFile, Preprocessor, ShaderSource, VariantsParser, VariantExpander), the stage compilation with glslang (StageCompiler, DeclarationReader, DeclarationChecker, LocationAssigner, GlslangLog), the reflection (Reflector), the translators of each target (MetalTranslator, HlslTranslator, GlslTranslator, WgslTranslator, SpirvTranslator, SpirvPatcher, TargetBindings), the Metal libraries (MetalLibraryCompiler), the target of ports (PortTranslator), the tools they run (ToolProcess, WorkFolder), the package writer and reader with their bytes (ByteWriter, ByteReader) and the thread pool.
tools/Main.cpp            The entry point of haylen-shaderc, which only forwards to CommandLine.
tests/                    The GoogleTest suite, its support classes in support/ and its data in data/.
docs/                     The language guide, language.md, and the package format, format.md.
extras/images/            The Haylen symbol that the README shows.
.github/workflows/        ci.yml, which builds and tests every push, and release.yml, which publishes a release for a version tag.
```

## Architecture

- `Compiler::compile` runs the pipeline: it checks the options, the `Preprocessor` reads the tags of the source and of the files it includes into a `ShaderSource` whose every line keeps its file and line, `VariantExpander` expands the `@variants` tags into the variants of every program, every variant compiles its two stages to SPIR-V in `StageCompiler` and is reflected by `Reflector`, the tags are checked against what the stages declare, every program is translated for every target, the translations are assembled into a `Package` that lists each distinct stage code once, grouped by target, and `MetalLibraryCompiler` compiles the Metal libraries and `PortTranslator` writes the target of a port that the options ask for.
- Errors are collected, never thrown one at a time: a stage that fails gives `CompileError` with every `Diagnostic` it found, the compiler reports the errors of the tags first, then of the stages, then of the targets, and it writes no package while there are errors. Wrong options throw `std::invalid_argument`, and a package that cannot be written throws `std::runtime_error`.
- `CommandLine::run` parses the arguments and exits with `CommandLine::kSuccess` (0), `kCompileFailed` (1) or `kBadArguments` (2).
- The library initializes glslang and Tint once per process in the constructor of `Compiler` and finalizes glslang in its destructor.

## Code standard

- C++20, warning-free with the warnings of `cmake/haylen-shaderc-warnings.cmake`, which apply to the targets of the project alone, while the targets of the dependencies build without warnings through `haylen_shaderc_disable_warnings`.
- Everything lives in the namespace `haylen::shaderc`. Types and enum values use `PascalCase`, functions, methods, variables and members `camelCase`, and constants `k` with `PascalCase`. Members have plain names, with no prefix or suffix, and no parameter or local reuses the name of a member. Getters use `get`, boolean queries `is`, `has` or `can`, and plain data structs without invariants expose public fields.
- One class per file, and the header and source of a class are named after it in `PascalCase`. Types owned by one class are nested in it. There are no free functions: utilities are static methods, helpers of a source file are private methods of its class, and operators are hidden friends. There are no namespace-scope variables. Every enum has exactly one table of its names, such as `Package::kTargetNames`, that every parser and writer uses.
- Errors and messages are complete sentences that start with a capital letter and end with a period, and mark commands, names and values with double quotes.
- Comments explain intent or context that the code does not say, each one a complete sentence on one line. Headers carry no comments that merely describe methods or members.
- Keep code compact: one blank line between blocks with different responsibilities, early returns, no `else` after `return`, minimal ordered includes, RAII and `const`.
- Format with `clang-format` and the `.clang-format` of the repository. It does not format lambdas well, so non-trivial lambdas sit between `// clang-format off` and `// clang-format on` markers and are formatted by hand.
- Dependencies are declared with CPM in `cmake/haylen-shaderc-dependencies.cmake`, each pinned to an archive and its SHA-256 at its latest release, Dawn among them.

## Tests

- Every behavior has a GoogleTest test in `tests/`: the language and its errors (`LanguageTest`), the source files (`SourceFileTest`), the reflection (`ReflectionTest`), every target (`TargetTest`), the package writer and reader (`PackageWriterTest`), the command line (`CommandLineTest`), the tools that a compilation runs (`ToolProcessTest`) and every shader of Haylen (`HaylenShadersTest` and `HaylenEngineShadersTest`).
- The tests check the targets with real tools: glslang for GLSL, the WGSL reader of Tint for WGSL and the validator of SPIRV-Tools for SPIR-V on every machine, the Metal compiler of Xcode when its Metal toolchain is installed and `fxc` when it is on the path. A test of a tool that is missing is skipped with the reason.
- Every fix comes with a regression test that fails without it. Tests verify behavior that matters, never restate the implementation.

## Commands

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
build/haylen-shaderc sprite.glsl --output sprite.shader
build/haylen-shaderc sprite.glsl --output sprite.shader --target msl-macos --target wgsl --metal-library msl-macos=macosx,air64-apple-macos12.0
git ls-files '*.cpp' '*.hpp' | xargs clang-format -i
```

The first configuration downloads the dependencies, Dawn among them, whose configuration fetches its own sources with Python. The option `HAYLEN_SHADERC_BUILD_TESTS` builds the tests, and it is on when the project is the top-level project.

## Releases and CI

- The workflow `ci.yml` builds and tests every push on macOS, Linux, Windows x64 and Windows ARM64, and publishes nothing.
- The repository has one version, `1.0.0`, which `VERSION` holds, one tag, `v1.0.0`, and one GitHub release, `1.0.0`, whose name is its version alone, never a text around it.
- The pushed tag `v1.0.0` starts the workflow `release.yml`, which checks that the tag matches `VERSION`, builds `haylen-shaderc` for `macos-universal`, `linux-x64`, `linux-arm64`, `windows-x64` and `windows-arm64`, checks that each executable prints its version, compiles a shader of Haylen and needs nothing beyond the system, and publishes the archives `haylen-shaderc-<version>-<platform>` with `SHA256SUMS` in the release of the tag, replacing the archives it already holds.
- After every rebuild of the release, Haylen pins it with the commit of the tag, the SHA-256 of the source archive of that commit and the SHA-256 of every archive of the release.
- Runs are never cancelled. A run of a replaced commit is deleted once it finished, so the list of Actions holds only the CI run and the release run of the one commit.

## Working rules

- A commit message is one short lowercase sentence after a type prefix, `feature: ...`, `fix: ...`, `refactor: ...`, `perf: ...`, `test: ...`, `docs: ...`, `build: ...` or `chore: ...`, with no body and no trailer.
- Before every commit, the build is warning-free, the tests pass and the sources are formatted, and nothing private or temporary is staged: build outputs, caches (`build/`, `.cache/`, `.deps/`), local tool folders, logs, secrets or machine-specific paths.
- The branch `main` holds exactly one commit, `feature: add the haylen shader compiler`, and the version stays `1.0.0`. Every finished change amends that commit, force-pushes `main`, moves the tag `v1.0.0` to it with a force push, which rebuilds the release `1.0.0`, and deletes the CI and release runs of the commits it replaced. The repository never gets a second commit or another version.
