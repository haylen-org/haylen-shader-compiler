# 📦 The Haylen shader package format

A Haylen shader package, a `.shader` file, holds everything a renderer needs to make the programs of one shader source on any graphics API: the features of its variants, the properties that describe its members and textures for the tools of materials, the code of every stage for every target, the reflection of every program for every target and the binding of every resource for every target. The command `haylen-shaderc` writes it from a source of [the Haylen shader language](language.md).

The package is binary. A header comes first, then the index of the package, which a renderer reads once, and then the chunks of code, which a renderer decodes only when it makes a program whose code they hold. The index and every chunk are compressed with [zstd](https://facebook.github.io/zstd/) on their own, the chunks of a large target with a dictionary of its own, so a renderer reads the reflection of every program without decoding any code, and decodes the code of one program with the dictionary of its target without decoding the rest of the package. The index holds every distinct reflection, every distinct part of the reflections and every distinct interface of a target once, which the variants of a program and the targets share. The format version that this guide describes is 19. The same source and the same options always give the same bytes on one system. Between systems only the DXIL of some stages may differ, by an order inside DXC, so packages can be compared and cached by their contents.

## Numbers and strings

Every number is an unsigned integer in little-endian order: `u8` takes one byte, `u16` two, `u32` four and `u64` eight, and an `f32` is a float of 32 bits of IEEE 754 in the four bytes of a `u32`. A string is a `u16` with its length in bytes followed by its bytes in UTF-8, without a terminating zero. A list is a count, whose width the tables give, followed by its items.

## The header

| Offset | Field | Type | Meaning |
| --- | --- | --- | --- |
| 0 | `magic` | 8 bytes | Always the ASCII text `haylensh`. |
| 8 | `version` | u32 | The version of the format, 19. |
| 12 | `indexSize` | u32 | The size of the compressed index in bytes. |
| 16 | `indexLength` | u32 | The size of the index once it is decompressed. |
| 20 | `index` | `indexSize` bytes | The index, one zstd frame. |

The dictionaries follow the index and the chunks follow the dictionaries, one zstd frame each, and their offsets in the index count from the first byte after the index.

## The index

| Field | Type | Meaning |
| --- | --- | --- |
| `name` | string | The name of the source file without its folder and its extension, such as `sprite` for `shaders/sprite.glsl`. |
| `features` | u8 count | The features that the source declares with `@feature`, in the order it declares them. |
| `switches` | u8 count of strings | The names of the switches that the source declares with `@switch`, in the order it declares them. |
| `properties` | u16 count | The properties that the source declares with `@property`, each name once, in the order the stages first give them. |
| `taken` | u64 | The bits of the features that the source takes itself: the ones that the `@variants` lines of its programs name, also those that `--without` left out, and the [attributes](language.md#attributes) that its code reads although no variant takes them. A source whose variants a library declares for every program has only such attributes. |
| `named` | u8 | 1 for a [material graph](material-graphs.md#variants) that names its features, and 0 for any other source. |
| `graphFeatures` | u8 count of strings | The names of the `features` of the graph, in their order, only when `named` is 1. |
| `targets` | u8 count of u8 | The targets that the programs hold, each the number of its row in the table of targets below, in that order. |
| `dictionaries` | u8 count | The dictionaries that the chunks of large targets compress with. |
| `chunks` | u32 count | The chunks of code. |
| `sources` | u32 count | The code of every stage of every program for every target, each distinct code once, grouped by target in the order of the targets, and within a target in the order of the smallest key of the programs that use them, then in the order that the programs first use them. |
| `blocks` | u32 count | The uniform blocks of the reflections, each distinct block once, in the order that the reflections first name them. |
| `storageBuffers` | u32 count | The storage buffers of the reflections, each distinct one once, in the same order. |
| `attributeLists` | u32 count | The lists of attributes of the reflections, each distinct list once, in the same order, as the tables of lists that follow. |
| `blockLists` | u32 count | The lists of blocks. |
| `storageBufferLists` | u32 count | The lists of storage buffers. |
| `textureLists` | u32 count | The lists of textures. |
| `samplerLists` | u32 count | The lists of samplers. |
| `imageLists` | u32 count | The lists of storage images. |
| `tileInputLists` | u32 count | The lists of tile inputs. |
| `frameLists` | u32 count | The lists of stream frames. |
| `pairLists` | u32 count | The lists of texture and sampler pairs. |
| `layouts` | u32 count | The reflections of the programs for their targets, each distinct reflection once, in the order that the programs first use them. |
| `interfaces` | u32 count | The entry points and bindings of the programs for one target, each distinct one once, in the order that the programs first use them. |
| `sourcePrograms` | u16 count of strings | The names that `@program` gives the programs, each name once, in the order of the source. |
| `programs` | u32 count | Every program. |
| `codes` | u32 count | The code of the programs for their targets, those of each program together, in the order of the programs. |
| `nameOrder` | u32 for each program | The numbers of the programs in the order of the bytes of their names. |
| `keyOrder` | u32 for each program | The numbers of the programs in the order of their `program` and then of their `key`. |

A reader checks every count, offset, size and number of a table against what it holds before it uses them, and refuses a package whose index holds more or fewer bytes than its fields. The entries of `layouts`, `programs`, `codes` and the two orders take the same bytes each, so a reader finds an entry by its number, leaves the tables as they are and checks an entry once it asks for it. The orders find a program by its name, or by its `@program` and its features, with a binary search.

### Features

| Field | Type | Meaning |
| --- | --- | --- |
| `name` | string | The name of the feature. |
| `defines` | u8 count of strings | The names that a variant with the feature defines for the preprocessor, none for a feature of `@constant`. |
| `constant` | string | The name of the boolean constant of a feature of `@constant`, which the code reads, or empty for a feature of defines. |

The place of a feature in the list is its bit in the keys of the programs: the first feature is the bit 1, the second the bit 2, the third the bit 4, and so on. A source declares at most 64 features and switches together.

The code of the targets `msl-macos`, `msl-ios`, `msl-ios-simulator`, `wgsl` and `spirv` keeps every constant that a variant of the package takes as a specialization constant whose id is the place of its feature in the list, from 0: a function constant of Metal at that index, an override of WGSL with that id and a specialization constant of SPIR-V with that constant id, each `false` unless a device sets it. A device that makes a program of one of these targets sets each constant to the bit of its feature in the key of the program, so the variants that differ only in constants share one code. The code of the other targets holds the values of its variant, and the code of `port` keeps the constants of the target that the shader tool of the port reads.

### Switches

The index holds a u8 count of strings, the names of the switches of `@switch` in the order of the source.

The place of a switch in the list gives the id of its constant, which counts down from 63: the first switch has the id 63, the second 62, and so on, so the ids never meet those of the features. The code of `msl-macos`, `msl-ios`, `msl-ios-simulator`, `wgsl` and `spirv` keeps each switch that a stage reads as a specialization constant with that id, `false` unless a device sets it. A device sets the constant of every switch to `true`, besides those whose part it leaves out of the program. The code of the other targets holds every part, and the code of `port` keeps the constants of the target that the shader tool of the port reads.

### Properties

| Field | Type | Meaning |
| --- | --- | --- |
| `name` | string | The name of the member of a uniform block or of the texture that the property describes. |
| `flags` | u8 | The bit 1 when the member is a color and the bit 2 when it has a range. The other bits are 0. |
| `minimum` | f32 | The smallest value of the range, only when the bit 2 of `flags` is set. |
| `maximum` | f32 | The largest value of the range, only when the bit 2 of `flags` is set. |
| `options` | u8 count of strings | The names of the values of an integer, whose value is the place of an option, or none. |
| `unit` | string | The unit of the numbers of the member, or empty. |
| `group` | string | The group that the property shows in, or empty. |

### Dictionaries

| Field | Type | Meaning |
| --- | --- | --- |
| `offset` | u32 | Where the dictionary starts, counted from the first byte after the index. |
| `size` | u32 | The size of the compressed dictionary in bytes. |
| `length` | u32 | The size of the dictionary once it is decompressed. |

A dictionary of zstd holds the pieces of code that the chunks of one target repeat, so each chunk stores them once in the dictionary instead of once in every chunk. A target has a dictionary when its sources span more than one chunk and hold at least 1.6 MiB, a hundred times the smallest dictionary of 16 KiB, and zstd trains it from those sources, each code and each library a sample, with the fast cover trainer and fixed parameters, a segment of 2048 bytes, matches of 8 bytes and a table of 2²⁰ frequencies, from at most the first GiB of the sources, and it measures the tables of the dictionary at level 3 of zstd while the chunks compress at level 19, or at level 9 in a package with source maps, which writes in a third of the time and is about a sixth larger. It takes a hundredth of the bytes of the sources, up to 4 MiB. A tool that writes a package with fewer sources of a target keeps the dictionary of the target while the sources it keeps hold at least a hundred times its bytes, and compresses them without one otherwise.

### Chunks

| Field | Type | Meaning |
| --- | --- | --- |
| `offset` | u32 | Where the chunk starts, counted from the first byte after the index. |
| `size` | u32 | The size of the compressed chunk in bytes. |
| `length` | u32 | The size of the chunk once it is decompressed. |
| `dictionary` | u8 | The dictionary that the chunk compresses with, counted from 1, or 0 for a chunk without one. |

A chunk holds the code of at most 16 sources of one target, or 32 of `dxil`, whose bitcode shares the fewest bytes with its dictionary, one after the other, each followed by its library when it has one. A renderer that makes a program decodes the chunks that hold its stages, which hold the stages of other variants too, and the dictionary of their target, and never the whole package, and a tool that keeps the variants of some features decodes only the chunks that hold their sources. The sources of a target sit together, the vertex stages first, then the fragment stages and the compute stages, each in the order of the bytes of its code and its Metal library and then of the smallest key of the variants that use it, since codes of a stage with about as much code turn on the same parts of it, so each chunk holds codes that repeat each other.

### Sources

| Field | Type | Meaning |
| --- | --- | --- |
| `target` | u8 | The target of the code, the number of its row in the table of targets. |
| `chunk` | u32 | The chunk that holds the code. |
| `offset` | u32 | Where the code starts in the decompressed chunk. |
| `size` | u32 | The size of the code in bytes. |
| `librarySize` | u32 | The size of the library that follows the code in the chunk, the Metal library of Metal code or the bytecode of HLSL, or 0 for a source without one. |

The code of a source is the text of the source of a shading language, in UTF-8, the bytes of a SPIR-V module, as [Modules of SPIR-V](#modules-of-spir-v) describes, or for `dxil` the bytes of a DXIL container, which DXC validated and signed, so Direct3D 12 makes a program of it as it is. The Metal targets share one source where they translate a stage into the same text, unless the compilation gave their targets Metal libraries, which differ for each target. Every other target keeps sources of its own, also where its text equals the text of another target, such as the code of GLSL ES 3.00 that takes the version of GLSL ES 3.10 to read the samples of a multisampled texture. A Metal library is the `.metallib` file that the Metal toolchain of Xcode compiles from the code, which `--metal-library` asks for, so a Metal device loads it instead of compiling the code when it makes the program. The bytecode of HLSL is the DXBC container of shader model 5.0 that the shader compiler of Windows makes from the code, with the entry point and the profile that the programs give it, which `--hlsl-bytecode` adds, so a device of Direct3D 11, or of Direct3D 12 on a driver without shader model 6.1, takes it instead of compiling the code. The code stays in the package beside either one, for a device that makes its own.

### Programs

| Field | Type | Meaning |
| --- | --- | --- |
| `program` | u16 | The number in `sourcePrograms` of the name that `@program` gives the program in the source, which all its variants share. |
| `key` | u64 | The features of the variant, one bit for each, as the list of features numbers them. A program without variants has the key 0. |
| `shown` | u64 | The bits of `key` whose features the name of the variant shows, as [the language guide](language.md#variants) tells. |
| `kind` | u8 | 0 for a render program, whose stages are the vertex stage and the fragment stage, and 1 for a compute program, whose stage is the compute stage. |
| `requirements` | u8 | The requirements of the stages of the variant, as [the language guide](language.md#requirements) describes, with the bit 1 for `subgroups`, the bit 2 for `multiview` and the bit 4 for `tileread`. A device that lacks one refuses the program. |
| `firstCode` | u32 | The number in `codes` of the first code of the program, the one after the last code of the program before it. |
| `codeCount` | u8 | The count of its codes, one for each target of the index that runs it, in the order of the index. A target runs a program when its devices run the kind of the program, which `glsl300es` does not for a compute program, and its language has every requirement of the program, as [the targets of the language guide](language.md#targets) list. The target `port` comes last and holds the code of a program when the target that the shader tool of the port read holds it. |

The name of a program is the name that `program` gives, followed by `_` and the name of every feature of `shown`, in the order of the features. No two programs of a package share a name, or the same `program` and `key`.

The programs follow the source: every program of the source in the order it declares them, and within a program its variants in the order that its `@variants` tags and their groups give them.

### Codes

| Field | Type | Meaning |
| --- | --- | --- |
| `target` | u8 | The target of the code, the number of its row in the table of targets. |
| `source` | u32 | The number in `sources` of the vertex stage of a render program, or of the compute stage of a compute program. |
| `fragment` | u32 | The number in `sources` of the fragment stage of a render program, and 0 for a compute program. |
| `layout` | u32 | The number of its reflection in `layouts`. |
| `interface` | u32 | The number of its entry points and bindings in `interfaces`. |

The targets whose devices read storage buffers compile the stages with `HAYLEN_STORAGE_BUFFERS` defined and `glsl300es` without it, as [the language guide](language.md#storage-buffers) describes, so a program may hold one reflection for `glsl300es` and another for the other targets.

### Lists

The variants of a program differ in few parts of their reflections, so the index holds each list of parts once and a reflection names its lists by their numbers. Every list is a u8 count followed by its items, and a list without items is a list like any other:

| Table | Items | Meaning |
| --- | --- | --- |
| `attributeLists` | [Attributes](#attributes) | The inputs of a vertex stage, in the order of their locations. |
| `blockLists` | u32 | The numbers in `blocks` of the uniform blocks of the stages, in the order of their slots. |
| `storageBufferLists` | u32 | The numbers in `storageBuffers` of the storage buffers of the stages, in the order of their slots. |
| `textureLists` | [Textures](#textures) | The textures of the stages, in the order of their slots. |
| `samplerLists` | [Samplers](#samplers) | The samplers of the stages, in the order of their slots. |
| `imageLists` | [Images](#images) | The storage images of a compute stage, in the order of their slots. |
| `tileInputLists` | [Tile inputs](#tile-inputs) | The tile inputs of a fragment stage, in the order of their slots. |
| `frameLists` | [Frames](#frames) | The stream frames of the stages, in the order of the slots of their textures. |
| `pairLists` | [Pairs](#pairs) | The texture and sampler pairs that the stages sample with, in the order of the stages, then in the order of their texture slots and sampler slots. |

### Layouts

| Field | Type | Meaning |
| --- | --- | --- |
| `attributes` | u32 | The number of its list in `attributeLists`. |
| `blocks` | u32 | The number of its list in `blockLists`. |
| `storageBuffers` | u32 | The number of its list in `storageBufferLists`. |
| `textures` | u32 | The number of its list in `textureLists`. |
| `samplers` | u32 | The number of its list in `samplerLists`. |
| `images` | u32 | The number of its list in `imageLists`. |
| `tileInputs` | u32 | The number of its list in `tileInputLists`. |
| `frames` | u32 | The number of its list in `frameLists`. |
| `pairs` | u32 | The number of its list in `pairLists`. |
| `outputs` | u8 | The number of color outputs of the fragment stage, which is its highest output location plus one, and 0 for a compute program. |
| `workgroupSize` | 3 u16 | The size of the workgroups of the compute stage along x, y and z, which a renderer dispatches the counts of workgroups with, and 0 for a render program. |

A compute program has no attributes. Every declared uniform block, storage buffer, texture, sampler, storage image and tile input appears in the reflection, also when the stages never read it, so the layout of a program stays the same while its code changes and the variants of a program share it. A pair appears only when a stage samples with it.

### Attributes

| Field | Type | Meaning |
| --- | --- | --- |
| `location` | u8 | The location of the input, which the vertex layout of a pipeline feeds. |
| `name` | string | The name of the input, which the GLSL targets keep. |
| `type` | string | The GLSL type of the input: `float`, `vec2`, `vec3`, `vec4`, `int`, `ivec2`, `ivec3`, `ivec4`, `uint`, `uvec2`, `uvec3` or `uvec4`. |

### Blocks

| Field | Type | Meaning |
| --- | --- | --- |
| `name` | string | The name of the block. |
| `stages` | u8 | The stages that read the block, the bit 1 for the vertex stage, the bit 2 for the fragment stage and the bit 4 for the compute stage, where both stages of a render program read a block that they declare the same way. A device binds the block to every stage of the mask. |
| `slot` | u8 | The binding of the block in the source, from 0 to 7. |
| `size` | u32 | The size of the block in bytes, a multiple of 16. |
| `members` | u16 count | The members of the block in the order the source declares them. |

Every member of a block or a storage buffer has these fields:

| Field | Type | Meaning |
| --- | --- | --- |
| `name` | string | The name of the member. |
| `type` | string | The GLSL type of the member or of its elements: `float`, `vec2`, `vec3`, `vec4`, `int`, `ivec2`, `ivec3`, `ivec4` or `mat4`, and in a storage buffer also `uint`, `uvec2`, `uvec3` or `uvec4`. |
| `count` | u32 | The number of elements of an array, 1 for a member that is not an array, and 0 for the array without a size that ends a storage buffer. |
| `offset` | u32 | The offset of the member in bytes from the start of the block or the buffer, by the std140 rules in a block, where every element of an array starts on 16 bytes, and by the std430 rules in a storage buffer. |
| `stride` | u32 | The bytes from one element of an array to the next, or 0 for a member that is not an array. |
| `read` | u8 | 1 when the stage reads the member, or a compute stage reads or writes it, and 0 when it does not, once the code that changes no output of the stage is left out, such as a value that only a field of a structure that nothing reads takes. |

A renderer fills the bytes of a block by these offsets and hands all `size` bytes to every target.

### Storage buffers

| Field | Type | Meaning |
| --- | --- | --- |
| `name` | string | The name of the storage buffer. |
| `stage` | u8 | The stage that declares the buffer. |
| `slot` | u8 | The binding of the buffer in the source, from 0 to 7. |
| `size` | u32 | The size in bytes of the members before the array without a size that may end the buffer, by the std430 rules. |
| `stride` | u32 | The bytes of each element of the array without a size that ends the buffer, or 0 for a buffer without one. |
| `access` | u8 | How the stage uses the buffer: 0 for `read`, a buffer that it only reads, which every buffer of a vertex or a fragment stage is, 1 for `write`, a buffer that it only writes, and 2 for `read_write`, a buffer that it reads and writes. |
| `members` | u16 count | The members of the buffer in the order the source declares them. |

A renderer writes the bytes of a storage buffer by these offsets and binds a buffer of at least `size` bytes, followed by as many elements of `stride` bytes as the stages read.

### Textures

| Field | Type | Meaning |
| --- | --- | --- |
| `name` | string | The name of the texture. |
| `stage` | u8 | The stage that declares the texture. |
| `slot` | u8 | The binding of the texture in the source, from 0 to 31. |
| `type` | u8 | 0 for `2d`, 1 for `2d_array`, 2 for `3d`, 3 for `cube`, 4 for `cube_array` and 5 for `2d_multisample`. |
| `sampleType` | u8 | 0 for `float`, 1 for `unfilterable_float`, 2 for `depth`, 3 for `sint` and 4 for `uint`, as [the language guide](language.md#sample-types) describes. |

### Samplers

| Field | Type | Meaning |
| --- | --- | --- |
| `name` | string | The name of the sampler. |
| `stage` | u8 | The stage that declares the sampler. |
| `slot` | u8 | The binding of the sampler in the source, from 0 to 11. |
| `type` | u8 | 0 for `filtering`, 1 for `nonfiltering` and 2 for `comparison`. |

### Images

| Field | Type | Meaning |
| --- | --- | --- |
| `name` | string | The name of the storage image. |
| `stage` | u8 | The stage that declares the image, always 2, the compute stage. |
| `slot` | u8 | The binding of the image in the source, from 0 to 7. |
| `type` | u8 | 0 for `2d`, 1 for `2d_array` and 2 for `3d`, the numbers of the types of textures. |
| `format` | u8 | 0 for `rgba32f`, 1 for `rgba16f`, 2 for `r32f`, 3 for `rgba8`, 4 for `rgba8_snorm`, 5 for `rgba32ui`, 6 for `rgba16ui`, 7 for `rgba8ui`, 8 for `r32ui`, 9 for `rgba32i`, 10 for `rgba16i`, 11 for `rgba8i` and 12 for `r32i`. |
| `access` | u8 | 1 for `write`, an image that the stage only writes, and 2 for `read_write`, an image in the format `r32f`, `r32ui` or `r32i` that it reads and writes. |

### Tile inputs

A [tile input of the language guide](language.md#tile-inputs) belongs to the fragment stage.

| Field | Type | Meaning |
| --- | --- | --- |
| `name` | string | The name of the tile input. |
| `slot` | u8 | The binding of the tile input in the source, from 0 to 3. |
| `attachment` | u8 | The color attachment of the pass that the stage reads, from 0 to 3. |
| `sampleType` | u8 | 0 for `float`, 3 for `sint` and 4 for `uint`, the numbers of the sample types of textures. |
| `multisampled` | u8 | 1 when the stage reads the samples of the attachment one by one, and 0 when the attachment has one sample. |

### Frames

A stream frame of [the language guide](language.md#stream-frames) is also in the textures of the reflection at its slot, and every target reads it the way that its graphics API binds the images of a stream.

| Field | Type | Meaning |
| --- | --- | --- |
| `name` | string | The name of the frame. |
| `stage` | u8 | The stage that declares the frame. |
| `texture` | u8 | The slot of the texture of the frame, which holds the luma or the single plane of a frame that holds its colors on the Metal, HLSL and GLSL targets, a combined image sampler that the device makes with the conversion of the frame on `spirv` and an external texture on `wgsl`. |
| `planes` | u8 | 1 on the Metal, HLSL and GLSL targets, which read the planes of the frame apart and give the two slots that follow, and 0 on `spirv` and `wgsl`, which give none. |
| `chroma` | u8 | Only where `planes` is 1, the slot of the texture of the chroma, which is in the textures of the reflection too. |
| `conversion` | u8 | Only where `planes` is 1, the slot of the conversion block `<name>_conversion`, which is in the blocks of the reflection too, with the rows `red`, `green` and `blue` of the matrix that turns the luma, the chroma and 1 into each color and the count of the planes in `planes`. |

### Pairs

| Field | Type | Meaning |
| --- | --- | --- |
| `stage` | u8 | The stage that samples with the pair. |
| `texture` | u8 | The slot of the texture. |
| `sampler` | u8 | The slot of the sampler. |
| `name` | string | The name of the combined sampler of the GLSL targets, the name of the texture and the name of the sampler joined by an underscore. |

## Targets

| Number | Target | Language |
| --- | --- | --- |
| 0 | `msl-macos` | Metal Shading Language 2.0 for macOS, 2.1 for a stage that requires `subgroups` or 2.3 for a stage that requires `tileread` |
| 1 | `msl-ios` | Metal Shading Language 2.0 for iOS, 2.1 for a stage that requires `multiview` or 2.3 for a stage that requires `subgroups` |
| 2 | `msl-ios-simulator` | The same as `msl-ios` for the iOS simulator |
| 3 | `hlsl5` | HLSL for shader model 5.0 |
| 4 | `dxil` | DXIL of shader model 6.1, which DXC compiled from HLSL of shader model 6.1 and signed |
| 5 | `glsl430` | GLSL 4.30 |
| 6 | `glsl300es` | GLSL ES 3.00, GLSL ES 3.10 for a program with a multisampled texture, or GLSL ES 3.20 for a program with a cube array texture, without storage buffers |
| 7 | `glsl310es` | GLSL ES 3.10, or GLSL ES 3.20 for a program with a cube array texture, with storage buffers |
| 8 | `wgsl` | WGSL |
| 9 | `spirv` | SPIR-V 1.0 for Vulkan 1.1, or SPIR-V 1.3 for a stage that requires `subgroups` |
| 10 | `port` | The code that the shader tool of a port of Haylen writes for the device of the port, which `--port-command` runs, with the stages and bindings of the target it reads |

### Interfaces

An interface holds the entry points and the bindings of a program for one target:

| Field | Type | Meaning |
| --- | --- | --- |
| `stages` | u8 count | The entry point of each stage of the program, in the order of its stages. |
| `blocks` | u8 count | The binding of every uniform block, empty for the GLSL targets. |
| `storageBuffers` | u8 count | The binding of every storage buffer. |
| `textures` | u8 count | The binding of every texture, empty for the GLSL targets. |
| `samplers` | u8 count | The binding of every sampler, empty for the GLSL targets. |
| `images` | u8 count | The binding of every storage image. |
| `tileInputs` | u8 count | The binding of every tile input, which only the Metal and SPIR-V targets have. |
| `blockNames` | u8 count | The name of every uniform block for the GLSL targets, empty for the others. |

### Stages

| Field | Type | Meaning |
| --- | --- | --- |
| `stage` | u8 | The stage, 0 for the vertex stage, 1 for the fragment stage and 2 for the compute stage, which the stages of the program give in their order. |
| `entry` | string | The name of the entry point of the stage in its source, exactly as the translator writes it, such as `main0` for Metal and `main` for the other targets, SPIR-V included. |
| `profile` | string | The profile of the stage for `hlsl5`, `vs_5_0`, `ps_5_0` or `cs_5_0`, and for `dxil`, `vs_6_1`, `ps_6_1` or `cs_6_1`, and empty for the other targets. |

### Bindings of Metal, HLSL, WGSL and SPIR-V

Every binding is a `u8` slot, a `u8` set and a `u8` binding.

For the Metal, HLSL, WGSL and SPIR-V targets, `blocks`, `storageBuffers`, `textures`, `samplers`, `images` and `tileInputs` give every slot of the reflection, in the order of the slots, the set and the binding of the resource in the source of the target, and for the GLSL targets `storageBuffers` and `images` give every storage buffer and storage image its slot as its binding:

| Target | `blocks` | `storageBuffers` | `textures` | `samplers` | `images` | `tileInputs` |
| --- | --- | --- | --- | --- | --- | --- |
| Metal | The index of `[[buffer(n)]]`, counted from 0 in each stage in the order of the slots, where a block that both stages read takes in both the first index that neither stage gave yet. | The index of `[[buffer(n)]]`, counted on after the uniform blocks of the stage in the order of the slots. | The index of `[[texture(n)]]`, counted from 0 in each stage in the order of the slots. | The index of `[[sampler(n)]]`, counted from 0 in each stage in the order of the slots. | The index of `[[texture(n)]]`, counted on after the textures of the stage in the order of the slots. | The index of `[[color(n)]]`, which is the color attachment. |
| `hlsl5` and `dxil` | The number of the register `b`, counted from 0 in each stage in the order of the slots, where a block that both stages read takes in both the first number that neither stage gave yet. | For a buffer that the stage only reads, the number of the register `t` of a `ByteAddressBuffer`, which is 32 plus the slot, and for one that it writes, the number of the register `u` of an `RWByteAddressBuffer`, counted from 0 in each stage in the order of the slots. | The number of the register `t`, which is the slot. | The number of the register `s`, which is the slot. | The number of the register `u`, counted on after the storage buffers that the stage writes in the order of the slots. | None. |
| `wgsl` | The binding in `@group(0)`, which is the slot. | The binding in `@group(1)`, which is 32 plus the slot. | The binding in `@group(1)`, which is the slot. | The binding in `@group(1)`, which is 64 plus the slot. | The binding in `@group(1)`, which is 40 plus the slot. | None. |
| `spirv` | Set 0 and the slot. | Set 1 and 32 plus the slot. | Set 1 and the slot. | Set 1 and 64 plus the slot. | Set 1 and 40 plus the slot. | Set 1 and 48 plus the slot. |

The `access` of a storage buffer tells a device which binding of its graphics API takes it, a read-only storage buffer for `read` and a storage buffer that the stage writes for the others. The HLSL target numbers the registers `u` of a compute stage compactly, so a program that writes at most 8 storage buffers and storage images stays within the unordered access views of Direct3D 11.0. The Metal targets number textures and samplers compactly, since the oldest Apple GPUs that Metal runs on, the A8 and A10X, bind textures only from 0 to 30 and samplers only from 0 to 15. The Metal and HLSL targets give every binding the set 0 and WGSL the set of its group. The SPIR-V target gives every binding the `DescriptorSet` and `Binding` decorations of the variable in the module, so a Vulkan device builds the layout of descriptor set 0 from the uniform blocks and the layout of set 1 from the storage buffers, the storage images, the textures and the samplers. Every slot belongs to one stage, which the `stage` of the reflection names, so a device makes every binding visible to that stage alone, besides a uniform block, which a device makes visible to every stage of its `stages`. A Metal vertex stage that requires `multiview` also reads the first view and the count of views, two `uint` values, from `[[buffer(24)]]`, so a Metal device places its vertex buffers past that index.

The Metal sources read the vertex inputs through `[[stage_in]]`, with `[[attribute(n)]]` at the location of every attribute, and the HLSL sources give every vertex input the semantic `TEXCOORD` with its location as the index, so the attributes of the reflection describe the inputs of both.

### Uniform blocks of GLSL

The GLSL targets hold every uniform block that a stage reads as a uniform block of the `std140` layout without a binding, so their `blockNames` give every slot, a `u8`, the name of its block, a string. A renderer finds the block by that name with `glGetUniformBlockIndex`, which finds no block that the stages never read, since the code leaves it out, binds it to the binding point of its slot with `glUniformBlockBinding`, and binds the bytes of the block in a uniform buffer to that binding point. The layout of the block is the `std140` layout of the reflection, so the same bytes feed every target. The GLSL sources bind every storage buffer at its slot, as `storageBuffers` gives, bind textures through the combined samplers that `pairs` names, give the vertex inputs the names of `attributes`, and keep the depth of clip space from 0 to 1 that the source writes.

### Modules of SPIR-V

The sources of the `spirv` target are SPIR-V 1.0 modules, which every Vulkan 1.1 device accepts, or SPIR-V 1.3 modules for the stages that require `subgroups`, which Vulkan 1.1 accepts too. Each one holds the 32-bit words of the module, each word written as four bytes from the lowest to the highest, so every module starts with the bytes `03 02 23 07`, the magic number `0x07230203` in that order. A renderer reads every four bytes as one little-endian word and hands the words to `vkCreateShaderModule`.

The modules are the SPIR-V that glslang writes for the stages without the code that changes no output of a stage, a compute stage with the size of its workgroups in its `LocalSize` execution mode, with only the descriptor sets and bindings of the table above put in. A resource that no stage reads is part of the reflection and leaves the module. Their ids follow their contents instead of the order glslang made them in, so the modules of the variants repeat the same words where they hold the same code and their chunks compress together. They carry no names, no source text and no paths, which no driver reads, unless `--source-map` gives them the names of their variables and members, the text of the source and an `OpLine` for every instruction, with the paths of the files from the folder of the input or from the include folder that holds them, for the debuggers of the graphics APIs. The vertex inputs keep the locations of `attributes`, the inputs and outputs between the stages keep the locations that the compiler gives them, and each fragment output keeps its location, which is the index of its color attachment. The entry point of every stage is `main`. The vertex stage writes clip space as the source writes it, with y pointing up as in Metal and Direct3D, so a Vulkan device flips it with a viewport of negative height, which Vulkan 1.1 allows, and the depth of clip space goes from 0 to 1 as Vulkan expects.
