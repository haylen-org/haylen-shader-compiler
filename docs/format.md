# 📦 The Haylen shader package format

A Haylen shader package, a `.shader` file, holds everything a renderer needs to make the programs of one shader source on any graphics API: the features of its variants, the properties that describe its members and textures for the tools of materials, the code of every stage for every target, the reflection of every program for every target and the binding of every resource for every target. The command `haylen-shaderc` writes it from a source of [the Haylen shader language](language.md).

The package is binary. A header comes first, then the index of the package, which a renderer reads once, and then the chunks of code, which a renderer decodes only when it makes a program whose code they hold. The index and every chunk are compressed with [zstd](https://facebook.github.io/zstd/) on their own, so a renderer reads the reflection of every program without decoding any code, and decodes the code of one program without decoding the rest of the package. The index holds every distinct reflection and every distinct interface of a target once, which the variants of a program and the targets share. The format version that this guide describes is 10. The same source and the same options always give the same bytes, so packages can be compared and cached by their contents.

## Numbers and strings

Every number is an unsigned integer in little-endian order: `u8` takes one byte, `u16` two, `u32` four and `u64` eight, and an `f32` is a float of 32 bits of IEEE 754 in the four bytes of a `u32`. A string is a `u16` with its length in bytes followed by its bytes in UTF-8, without a terminating zero. A list is a count, whose width the tables give, followed by its items.

## The header

| Offset | Field | Type | Meaning |
| --- | --- | --- | --- |
| 0 | `magic` | 8 bytes | Always the ASCII text `haylensh`. |
| 8 | `version` | u32 | The version of the format, 10. |
| 12 | `indexSize` | u32 | The size of the compressed index in bytes. |
| 16 | `indexLength` | u32 | The size of the index once it is decompressed. |
| 20 | `index` | `indexSize` bytes | The index, one zstd frame. |

The chunks follow the index, one zstd frame each, and their offsets in the index count from the first byte after the index.

## The index

| Field | Type | Meaning |
| --- | --- | --- |
| `name` | string | The name of the source file without its folder and its extension, such as `sprite` for `shaders/sprite.glsl`. |
| `features` | u8 count | The features that the source declares with `@feature`, in the order it declares them. |
| `properties` | u16 count | The properties that the source declares with `@property`, each name once, in the order the stages first give them. |
| `targets` | u8 count of u8 | The targets that every program holds, each the number of its row in the table of targets below, in that order. |
| `chunks` | u32 count | The chunks of code. |
| `sources` | u32 count | The code of every stage for every target, each distinct code once, grouped by target in the order of the targets, and within a target in the order of the smallest key of the programs that use them, then in the order that the programs first use them. |
| `layouts` | u32 count | The reflections of the programs for their targets, each distinct reflection once, in the order that the programs first use them. |
| `interfaces` | u32 count | The entry points and bindings of the programs for one target, each distinct one once, in the order that the programs first use them. |
| `programs` | u32 count | Every program. |

A reader checks every count, offset and size against the bytes it holds before it uses them, and refuses a package whose index holds more or fewer bytes than its fields.

### Features

| Field | Type | Meaning |
| --- | --- | --- |
| `name` | string | The name of the feature. |
| `defines` | u8 count of strings | The names that a variant with the feature defines for the preprocessor. |

The place of a feature in the list is its bit in the keys of the programs: the first feature is the bit 1, the second the bit 2, the third the bit 4, and so on. A source declares at most 64 features.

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

### Chunks

| Field | Type | Meaning |
| --- | --- | --- |
| `offset` | u32 | Where the chunk starts, counted from the first byte after the index. |
| `size` | u32 | The size of the compressed chunk in bytes. |
| `length` | u32 | The size of the chunk once it is decompressed. |

A chunk holds the code of at most 16 sources of one target, one after the other, each followed by its Metal library when it has one. A renderer that makes a program decodes the chunks that hold its two stages, which hold the stages of the variants with keys next to its own too, and never the whole package. Since the sources follow the keys of their programs, a tool that keeps the variants of some features decodes only the chunks that hold their sources.

### Sources

| Field | Type | Meaning |
| --- | --- | --- |
| `target` | u8 | The target of the code, the number of its row in the table of targets. |
| `chunk` | u32 | The chunk that holds the code. |
| `offset` | u32 | Where the code starts in the decompressed chunk. |
| `size` | u32 | The size of the code in bytes. |
| `librarySize` | u32 | The size of the Metal library that follows the code in the chunk, or 0 for a source without one. |

The code of a source is the text of the source of a shading language, in UTF-8, or the bytes of a SPIR-V module, as [Modules of SPIR-V](#modules-of-spir-v) describes. The Metal targets share one source where they translate a stage into the same text, unless the compilation gave their targets Metal libraries, which differ for each target. Every other target keeps sources of its own, also where its text equals the text of another target, such as the code of GLSL ES 3.00 that takes the version of GLSL ES 3.10 to read the samples of a multisampled texture. A Metal library is the `.metallib` file that the Metal toolchain of Xcode compiles from the code, which `--metal-library` asks for, so a Metal device loads it instead of compiling the code when it makes the program.

### Programs

| Field | Type | Meaning |
| --- | --- | --- |
| `name` | string | The name of the program, the name of the variant as [the language guide](language.md#variants) gives it. |
| `program` | string | The name that `@program` gives the program in the source, which all its variants share. |
| `key` | u64 | The features of the variant, one bit for each, as the list of features numbers them. A program without variants has the key 0. |
| `code` | One for each target | The code of the program for every target of the index, in its order. |

The programs follow the source: every program of the source in the order it declares them, and within a program its variants in the order that its `@variants` tags and their groups give them.

The code of a program for one target has these fields:

| Field | Type | Meaning |
| --- | --- | --- |
| `vertex` | u32 | The index of the source of the vertex stage in `sources`. |
| `fragment` | u32 | The index of the source of the fragment stage in `sources`. |
| `layout` | u32 | The number of its reflection in `layouts`. |
| `interface` | u32 | The number of its entry points and bindings in `interfaces`. |

The targets whose devices read storage buffers compile the stages with `HAYLEN_STORAGE_BUFFERS` defined and `glsl300es` without it, as [the language guide](language.md#storage-buffers) describes, so a program may hold one reflection for `glsl300es` and another for the other targets.

### Layouts

| Field | Type | Meaning |
| --- | --- | --- |
| `attributes` | u8 count | The inputs of the vertex stage, in the order of their locations. |
| `blocks` | u8 count | The uniform blocks of both stages, in the order of their slots. |
| `storageBuffers` | u8 count | The storage buffers of both stages, in the order of their slots. |
| `textures` | u8 count | The textures of both stages, in the order of their slots. |
| `samplers` | u8 count | The samplers of both stages, in the order of their slots. |
| `pairs` | u8 count | The texture and sampler pairs that the stages sample with, the vertex stage first, then in the order of their texture slots and sampler slots. |
| `outputs` | u8 | The number of color outputs of the fragment stage, which is its highest output location plus one. |

Every declared uniform block, storage buffer, texture and sampler appears in the reflection, also when the stages never read it, so the layout of a program stays the same while its code changes and the variants of a program share it. A pair appears only when a stage samples with it.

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
| `stage` | u8 | The stage that declares the block, 0 for the vertex stage and 1 for the fragment stage. |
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
| `read` | u8 | 1 when the stage reads the member and 0 when it does not, once the code that changes no output of the stage is left out, such as a value that only a field of a structure that nothing reads takes. |

A renderer fills the bytes of a block by these offsets and hands all `size` bytes to every target.

### Storage buffers

| Field | Type | Meaning |
| --- | --- | --- |
| `name` | string | The name of the storage buffer. |
| `stage` | u8 | The stage that declares the buffer. |
| `slot` | u8 | The binding of the buffer in the source, from 0 to 7. |
| `size` | u32 | The size in bytes of the members before the array without a size that may end the buffer, by the std430 rules. |
| `stride` | u32 | The bytes of each element of the array without a size that ends the buffer, or 0 for a buffer without one. |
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
| 0 | `msl-macos` | Metal Shading Language 2.0 for macOS |
| 1 | `msl-ios` | Metal Shading Language 2.0 for iOS |
| 2 | `msl-ios-simulator` | Metal Shading Language 2.0 for the iOS simulator |
| 3 | `hlsl5` | HLSL for shader model 5.0 |
| 4 | `glsl430` | GLSL 4.30 |
| 5 | `glsl300es` | GLSL ES 3.00, GLSL ES 3.10 for a program with a multisampled texture, or GLSL ES 3.20 for a program with a cube array texture, without storage buffers |
| 6 | `glsl310es` | GLSL ES 3.10, or GLSL ES 3.20 for a program with a cube array texture, with storage buffers |
| 7 | `wgsl` | WGSL |
| 8 | `spirv` | SPIR-V 1.0 for Vulkan 1.1 |
| 9 | `port` | The code that the shader tool of a port of Haylen writes for the device of the port, which `--port-command` runs, with the stages and bindings of the target it reads |

### Interfaces

An interface holds the entry points and the bindings of a program for one target:

| Field | Type | Meaning |
| --- | --- | --- |
| `vertex` | Stage | The vertex stage. |
| `fragment` | Stage | The fragment stage. |
| `blocks` | u8 count | The binding of every uniform block, empty for the GLSL targets. |
| `storageBuffers` | u8 count | The binding of every storage buffer. |
| `textures` | u8 count | The binding of every texture, empty for the GLSL targets. |
| `samplers` | u8 count | The binding of every sampler, empty for the GLSL targets. |
| `blockNames` | u8 count | The name of every uniform block for the GLSL targets, empty for the others. |

### Stages

| Field | Type | Meaning |
| --- | --- | --- |
| `entry` | string | The name of the entry point of the stage in its source, exactly as the translator writes it, such as `main0` for Metal and `main` for the other targets, SPIR-V included. |
| `profile` | string | The profile that compiles the stage for `hlsl5`, `vs_5_0` or `ps_5_0`, and empty for the other targets. |

### Bindings of Metal, HLSL, WGSL and SPIR-V

Every binding is a `u8` slot, a `u8` set and a `u8` binding.

For the Metal, HLSL, WGSL and SPIR-V targets, `blocks`, `storageBuffers`, `textures` and `samplers` give every slot of the reflection, in the order of the slots, the set and the binding of the resource in the source of the target, and for the GLSL targets `storageBuffers` gives every storage buffer its slot as its binding:

| Target | `blocks` | `storageBuffers` | `textures` | `samplers` |
| --- | --- | --- | --- | --- |
| Metal | The index of `[[buffer(n)]]`, counted from 0 in each stage in the order of the slots. | The index of `[[buffer(n)]]`, counted on after the uniform blocks of the stage in the order of the slots. | The index of `[[texture(n)]]`, counted from 0 in each stage in the order of the slots. | The index of `[[sampler(n)]]`, counted from 0 in each stage in the order of the slots. |
| `hlsl5` | The number of the register `b`, counted from 0 in each stage in the order of the slots. | The number of the register `t` of a `ByteAddressBuffer`, which is 32 plus the slot. | The number of the register `t`, which is the slot. | The number of the register `s`, which is the slot. |
| `wgsl` | The binding in `@group(0)`, which is the slot. | The binding in `@group(1)`, which is 32 plus the slot. | The binding in `@group(1)`, which is the slot. | The binding in `@group(1)`, which is 64 plus the slot. |
| `spirv` | Set 0 and the slot. | Set 1 and 32 plus the slot. | Set 1 and the slot. | Set 1 and 64 plus the slot. |

The Metal targets number textures and samplers compactly, since the oldest Apple GPUs that Metal runs on, the A8 and A10X, bind textures only from 0 to 30 and samplers only from 0 to 15. The Metal and HLSL targets give every binding the set 0 and WGSL the set of its group. The SPIR-V target gives every binding the `DescriptorSet` and `Binding` decorations of the variable in the module, so a Vulkan device builds the layout of descriptor set 0 from the uniform blocks and the layout of set 1 from the storage buffers, the textures and the samplers. Every slot belongs to one stage, which the `stage` of the reflection names, so a device makes every binding visible to that stage alone.

The Metal sources read the vertex inputs through `[[stage_in]]`, with `[[attribute(n)]]` at the location of every attribute, and the HLSL sources give every vertex input the semantic `TEXCOORD` with its location as the index, so the attributes of the reflection describe the inputs of both.

### Uniform blocks of GLSL

The GLSL targets hold every uniform block as a uniform block of the `std140` layout without a binding, so their `blockNames` give every slot, a `u8`, the name of its block, a string. A renderer finds the block by that name with `glGetUniformBlockIndex`, binds it to the binding point of its slot with `glUniformBlockBinding`, and binds the bytes of the block in a uniform buffer to that binding point. The layout of the block is the `std140` layout of the reflection, so the same bytes feed every target. The GLSL sources bind every storage buffer at its slot, as `storageBuffers` gives, bind textures through the combined samplers that `pairs` names, give the vertex inputs the names of `attributes`, and keep the depth of clip space from 0 to 1 that the source writes.

### Modules of SPIR-V

The sources of the `spirv` target are SPIR-V 1.0 modules, which every Vulkan 1.1 device accepts. Each one holds the 32-bit words of the module, each word written as four bytes from the lowest to the highest, so every module starts with the bytes `03 02 23 07`, the magic number `0x07230203` in that order. A renderer reads every four bytes as one little-endian word and hands the words to `vkCreateShaderModule`.

The modules are the SPIR-V that glslang writes for the stages, with only the descriptor sets and bindings of the table above put in. They keep the names of their variables for the debuggers of the graphics APIs, and they carry no source text and no paths. The vertex inputs keep the locations of `attributes`, the inputs and outputs between the stages keep the locations that the compiler gives them, and each fragment output keeps its location, which is the index of its color attachment. The entry point of both stages is `main`. The vertex stage writes clip space as the source writes it, with y pointing up as in Metal and Direct3D, so a Vulkan device flips it with a viewport of negative height, which Vulkan 1.1 allows, and the depth of clip space goes from 0 to 1 as Vulkan expects.
