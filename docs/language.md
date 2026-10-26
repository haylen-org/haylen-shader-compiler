# 🖋️ The Haylen shader language

The Haylen shader language is GLSL 4.50 with a few tags around it. You write the vertex stage and the fragment stage of your shaders once, in the GLSL dialect that SPIR-V compilers read, with separate `texture2D` and `sampler` objects and a `layout(binding=N)` on every uniform block, storage buffer, texture and sampler. The tags split one file into stages, pair the stages into programs, share code between stages and files, and describe textures and samplers. The command `haylen-shaderc` compiles a source into a Haylen shader package with code for Metal, HLSL, desktop GLSL, GLSL ES, WGSL and SPIR-V, which [the format guide](format.md) describes.

## A first shader

The file below holds a whole shader. It draws a textured quad tinted by a color.

```glsl
// Draws a textured quad tinted by a color.
@vs sprite_vs
layout(binding=0) uniform sprite_vs_params {
    mat4 view_projection;
};

in vec2 corner;
out vec2 uv;

void main() {
    uv = corner;
    gl_Position = view_projection * vec4(corner, 0.0, 1.0);
}
@end

@fs sprite_fs
layout(binding=1) uniform sprite_fs_params {
    vec4 tint;
};
layout(binding=0) uniform texture2D sprite_texture;
layout(binding=0) uniform sampler sprite_sampler;

in vec2 uv;
out vec4 frag_color;

void main() {
    frag_color = texture(sampler2D(sprite_texture, sprite_sampler), uv) * tint;
}
@end

@program sprite sprite_vs sprite_fs
```

Compile it with this command:

```bash
haylen-shaderc sprite.glsl --output sprite.shader
```

## Tags

A tag is a line whose first character outside comments is `@`. The tag is the first word of the line, and the words after it are its arguments. A `//` comment may follow the arguments, and tags inside comments are never read, so you can comment a tag out like any other line.

```glsl
@vs sprite_vs // The vertex stage of the sprite.
// @fs old_fs is a comment, not a tag.
```

The compiler reads the tags before the C preprocessor of GLSL runs, so `#if` and `#ifdef` never hide a tag. They apply to the code between the tags as usual.

The language has these tags, and any other word that starts with `@` at the start of a line is an error:

| Tag | Where | What it does |
| --- | --- | --- |
| `@vs <name>` | Outside sections | Starts a vertex stage. |
| `@fs <name>` | Outside sections | Starts a fragment stage. |
| `@block <name>` | Outside sections | Starts a block of code that stages and other blocks include. |
| `@end` | Inside a section | Ends the stage or block that is open. |
| `@include <path>` | Outside sections | Reads the tags of another file. |
| `@include_block <name>` | Inside a section | Pastes a block where the tag is. |
| `@program <name> <vertex stage> <fragment stage>` | Outside sections | Pairs a vertex stage and a fragment stage into a program. |
| `@feature <name> <define>...` | Outside sections | Declares a feature of variants and the defines it compiles with. |
| `@variants <program> <group>...` | Outside sections | Declares the variants of a program, or with `*` of every program without variants of its own. |
| `@sample_type <texture> <type>` | Inside a section | Sets the sample type of a texture. |
| `@sampler_type <sampler> <type>` | Inside a section | Sets the type of a sampler. |
| `@property <name> <attribute>...` | Inside a section | Describes a member of a uniform block or a texture for the inspectors and editors of materials. |

Stages and blocks are the sections of a file. Outside sections a file holds only tags, comments and empty lines, so code outside a section is an error, since it would never compile.

Names of stages, blocks and programs are identifiers: they start with a letter or an underscore and go on with letters, digits and underscores. Stages share one set of names, blocks have another and programs a third, so a block may take the name of a stage.

## Stages

The tags `@vs` and `@fs` start a vertex stage and a fragment stage, and `@end` closes them. Everything between the tags is the GLSL of the stage, with a `void main()` function as its entry point. The compiler puts `#version 450` in front of every stage itself, so a stage never starts with a `#version` directive.

```glsl
@vs fullscreen_vs
out vec2 uv;

void main() {
    uv = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0;
    gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
}
@end
```

A stage compiles only when a program uses it, so a file may hold stages that only some programs, or none, use.

## Programs

The tag `@program` pairs a vertex stage with a fragment stage under a name, which is the name the program takes in the package. A file declares at least one program, and the stages may come before or after the tag. One stage may serve several programs.

```glsl
@program composite fullscreen_vs composite_fs
@program filter fullscreen_vs filter_fs
```

## Blocks

A block is code that stages and other blocks paste in with `@include_block`. Blocks hold the functions, uniform blocks, textures, inputs and outputs that several stages share, and a block may include other blocks. A block that includes itself, directly or through other blocks, is an error.

```glsl
@block lighting
float lighting_lambert(vec3 normal, vec3 light) {
    return max(dot(normalize(normal), normalize(light)), 0.0);
}
@end

@fs lit_fs
@include_block lighting
in vec3 normal;
out vec4 frag_color;

void main() {
    frag_color = vec4(vec3(lighting_lambert(normal, vec3(0.0, 0.0, 1.0))), 1.0);
}
@end
```

## Including files

The tag `@include` reads another file and makes its stages, blocks and programs part of the source. The path is the rest of the line, so it may hold spaces. A relative path resolves against the folder of the file that includes it first, and then against every folder that `--include` names, in the order the command line gives them. An absolute path is used as it is.

```glsl
@include haylen/material.glsl
@include common.glsl
```

Every file is read once, however many files include it, so two files may include the same library without declaring its blocks twice. The tag `@include` is only allowed outside sections, and the stages and blocks of a file always end in that file.

## Inputs and outputs

Inputs and outputs need no locations in the source, since the compiler gives them their locations:

- The inputs of the vertex stage, which are the vertex attributes, take locations from 0 in the order the stage declares them.
- The outputs of the vertex stage take locations from 0 in the order the stage declares them.
- Every input of the fragment stage takes the location of the output of the vertex stage with the same name, so the fragment stage may declare its inputs in any order and may leave outputs of the vertex stage out.
- The outputs of the fragment stage, which are its color outputs, take locations from 0 in the order the stage declares them.

A declaration may still give its own location with `layout(location=N)`, and the declarations without one take the first free locations after it. An input of the fragment stage with a location needs the same location as the output it reads. A program writes at most 4 colors, at the locations 0 to 3, which OpenGL ES 3.0 and WebGL2 guarantee every device, so a color output that reaches location 4 or later is an error.

```glsl
@vs lines_vs
in vec2 position;
in vec4 color0;
out vec4 color;
out float fade;

void main() {
    color = color0;
    fade = position.y;
    gl_Position = vec4(position, 0.0, 1.0);
}
@end

@fs lines_fs
in float fade;
in vec4 color;
layout(location=0) out vec4 frag_color;

void main() {
    frag_color = color * fade;
}
@end
```

Here `position` takes location 0 and `color0` location 1, `color` takes location 0 and `fade` location 1 in both stages, and `frag_color` writes the first color output.

An output of the vertex stage that the fragment stage leaves out stays inside the vertex stage as a private variable. Every target then passes only the values that the fragment stage declares, and both stages of the HLSL target list the same values in the same order, which Direct3D needs to link them.

Vertex inputs are `float`, `vec2`, `vec3`, `vec4`, `int`, `ivec2`, `ivec3`, `ivec4`, `uint`, `uvec2`, `uvec3` or `uvec4`. Every input of the fragment stage has the type of the output with the same name, and an input without such an output is an error. Input and output blocks are not supported, so every input and output is a variable of its own.

OpenGL ES 3.0 and WebGL2 guarantee the inputs of a fragment stage 15 rows of 4 components, counted as GLSL ES 3.00 packs them, and the `glsl300es` target fails a program whose fragment stage needs more, with a sentence that names the program, its two stages and the rows it takes. The count follows the packing rules of GLSL ES 3.00:

- Only the inputs that the fragment stage reads count, and so do the special inputs `gl_FragCoord`, `gl_FrontFacing` and `gl_PointCoord` when it reads them.
- Structures count as their members, and every element of an array takes a row of its own.
- The types pack in this order: matrices of side 4, `mat2`, which takes two whole rows, `vec4`, matrices of side 3, `vec3`, `vec2` and scalars, with the flat values of a type before the smooth ones and the larger arrays first. A matrix takes the space of the square matrix of its larger side.
- Vectors and matrices take successive rows from the first column. A `vec2` that finds no rows there takes the highest rows where it fits, at the first or the third column.
- A scalar takes the column whose free run of rows that holds it is the smallest, at the lowest rows of that run, so scalars fill the free columns beside `vec3` and `vec2`.
- A row holds flat or smooth values but not both.

A fragment stage that reads `gl_FrontFacing` counts one more flat scalar beside it, the turn of clip space that the OpenGL devices of Haylen hand it when their driver has no clip control, so a program that fits here fits on those devices too. The vertex stage passes only the outputs that the fragment stage reads, so its own 16 rows never run out first. Uniform blocks, textures and samplers stay within their own limits, which the reflection of the package holds for a renderer to check.

## Uniform blocks

A uniform block holds the values that the program reads for a draw. Every uniform block has a binding from 0 to 7, which is its slot, and no two uniform blocks of a program share a slot, whichever stage declares them. The members of a block follow the std140 layout, and the block takes whole vectors of 16 bytes, so the size of a block is the end of its last member rounded up to a multiple of 16. The reflection marks each member that a stage reads once the optimizer of SPIR-V left out the code that changes no output of the stage, so a renderer knows which values a program depends on, such as whether a program reads the time.

```glsl
layout(binding=2) uniform water_params {
    vec4 deep_color;
    vec2 flow;
    float time;
    float weights[3];
};
```

Members are `float`, `vec2`, `vec3`, `vec4`, `int`, `ivec2`, `ivec3`, `ivec4` or `mat4`, or arrays of them. In the block above, `deep_color` starts at byte 0, `flow` at byte 16, `time` at byte 24 and `weights` at byte 32, where every element of an array takes 16 bytes, and the block takes 80 bytes.

Every target holds a uniform block with the same layout, so one block may mix floats and integers, and the bytes of a block feed every target alike.

## Storage buffers

A storage buffer holds data that a stage reads by index, such as the records of the instances of a draw or the lights of a scene, in a buffer far larger than a uniform block. Stages only read storage buffers, so every one is a `readonly buffer` with a binding from 0 to 7, which is its slot, and no two storage buffers of a program share a slot, whichever stage declares them. The members follow the std430 layout, and the last member may be an array without a size, whose length is the rest of the buffer that the renderer binds.

```glsl
#ifdef HAYLEN_STORAGE_BUFFERS
layout(binding=1) readonly buffer scene_lights {
    uvec4 counts;
    float weights[3];
    vec4 colors[];
};
#endif
```

Members are `float`, `vec2`, `vec3`, `vec4`, `int`, `ivec2`, `ivec3`, `ivec4`, `uint`, `uvec2`, `uvec3`, `uvec4` or `mat4`, or arrays of them. In the buffer above, `counts` starts at byte 0, `weights` at byte 16, where every element takes 4 bytes since std430 packs arrays of scalars, and `colors` at byte 32, with 16 bytes for each element. The size of the buffer before its array without a size is 32 bytes, and the stride of that array is 16. A stage never reads the length of that array, since Metal hands a stage no length of a buffer, so a buffer keeps the number of its elements in a member of its own or in a uniform block.

OpenGL ES 3.0 and WebGL2 have no storage buffers, so the compiler compiles the stages of every target but `glsl300es` with the name `HAYLEN_STORAGE_BUFFERS` defined as `1`, and the stages of `glsl300es` without it. A stage declares its storage buffers and the code that reads them inside `#ifdef HAYLEN_STORAGE_BUFFERS` and keeps other code for the devices without storage buffers in the `#else` branch, such as a texture of data that it reads with `texelFetch`. A storage buffer that a stage of the `glsl300es` target would still read is an error that names the stage and the buffer. A program whose stages never name `HAYLEN_STORAGE_BUFFERS` compiles once for every target.

## Textures and samplers

Textures and samplers are separate objects, which the stage combines where it samples:

```glsl
layout(binding=0) uniform texture2D color_texture;
layout(binding=0) uniform sampler color_sampler;

vec4 color_at(vec2 uv) {
    return texture(sampler2D(color_texture, color_sampler), uv);
}
```

Textures are `texture2D`, `texture2DArray`, `texture3D`, `textureCube`, `textureCubeArray` or `texture2DMS`, and an `i` or a `u` in front makes them hold signed or unsigned integers, such as `itexture2D` or `utextureCubeArray`. Samplers are `sampler`, or `samplerShadow` for samplers that compare depths. A stage combines a texture and a sampler with the constructor of the type of the texture, such as `sampler2D(...)` or `samplerCubeArray(...)`, or with the shadow form of that constructor and a `samplerShadow` to compare depths, such as `samplerCubeArrayShadow(...)`. A cube array texture is an array of cube maps, which a stage samples with a direction in `xyz` and the index of the cube in `w`:

```glsl
@sample_type shadow_texture depth
layout(binding=2) uniform textureCubeArray probe_texture;
layout(binding=5) uniform textureCubeArray shadow_texture;
layout(binding=1) uniform sampler probe_sampler;
layout(binding=3) uniform samplerShadow shadow_sampler;

vec4 probe_at(vec3 direction, float cube) {
    return texture(samplerCubeArray(probe_texture, probe_sampler), vec4(direction, cube));
}

float lit_at(vec3 direction, float cube, float depth) {
    return texture(samplerCubeArrayShadow(shadow_texture, shadow_sampler), vec4(direction, cube), depth);
}
```

A `texture2DMS` holds the samples of a multisampled image, which a stage reads one by one with `texelFetch`, at a pixel and the index of a sample, through the constructor `sampler2DMS(...)` with a sampler, such as a resolve of its own that weighs the samples of each pixel. No sampler filters the samples, so its sampler takes the type `nonfiltering`, and a multisampled texture that holds floats has the sample type `unfilterable_float`. An array of multisampled images is not part of the language:

```glsl
@sampler_type samples_sampler nonfiltering
layout(binding=0) uniform texture2DMS view_samples;
layout(binding=0) uniform sampler samples_sampler;

vec4 sample_at(ivec2 pixel, int index) {
    return texelFetch(sampler2DMS(view_samples, samples_sampler), pixel, index);
}
```

Textures bind from 0 to 31 and samplers from 0 to 11, and like uniform blocks no two textures, or two samplers, of a program share a slot. Every pair of a texture and a sampler that a stage combines becomes a texture sampler pair of the program, named after the texture and the sampler joined by an underscore, such as `color_texture_color_sampler`.

### Sample types

The sample type of a texture tells the graphics API how the program reads it:

| Sample type | Meaning |
| --- | --- |
| `float` | Floats that samplers may filter. |
| `unfilterable_float` | Floats that only samplers without filtering read, such as the texels of a 32-bit float texture. |
| `depth` | Depths. |
| `sint` | Signed integers. |
| `uint` | Unsigned integers. |

A texture that holds floats has the sample type `float`, a multisampled one `unfilterable_float`, an `itexture` has `sint` and a `utexture` has `uint`. The tag `@sample_type` gives a texture that holds floats and is not multisampled the sample type `unfilterable_float` or `depth` instead:

```glsl
@fs light_fs
@sample_type shadow_texture unfilterable_float
@sampler_type shadow_sampler nonfiltering
layout(binding=3) uniform texture2D shadow_texture;
layout(binding=2) uniform sampler shadow_sampler;
// ...
@end
```

### Sampler types

| Sampler type | Meaning |
| --- | --- |
| `filtering` | A sampler that may filter. |
| `nonfiltering` | A sampler that never filters, for textures whose sample type is `unfilterable_float`. |
| `comparison` | A sampler that compares depths. |

A `sampler` has the type `filtering`, and the tag `@sampler_type` gives it the type `nonfiltering` instead. A `samplerShadow` has the type `comparison`.

### Where the tags go

The tags `@sample_type` and `@sampler_type` go inside a stage or a block. A tag belongs to the stage it is written in, and a tag in a block belongs to every stage that includes the block, so a library can keep a texture and its sample type together. A tag that names a texture or a sampler that its stage never declares, neither in a variant nor on a line of code outside its comments that no variant compiles, such as a texture of a feature that the variants of the source never take, is an error, and so is a tag that gives a texture or a sampler a type that its declaration does not allow, or a second tag that gives the same texture or sampler another type.

## Properties

The tag `@property` describes a member of a uniform block or a texture for the tools that show the values of a material, such as an inspector or an editor, which read the description from the package and never from the source. It takes the name of the member or the texture and one or more attributes:

| Attribute | For | Meaning |
| --- | --- | --- |
| `color` | A `vec3` or `vec4` member | The member is a color, which a tool edits with a color picker. |
| `range=<min>,<max>` | A member of numbers | The smallest and the largest value of the numbers of the member, the smallest first, which a tool edits with a slider. |
| `options=<name>,<name>...` | An `int` member | The names of the values of the member, whose value is the place of an option, from 0, which a tool edits with a list. |
| `unit=<text>` | A member of numbers | The unit of the numbers of the member, such as `m` or `lm`, which a tool shows next to the value. |
| `group=<text>` | A member or a texture | The group that the property shows in, so a tool shows the properties of one group together. |

A value that holds spaces goes in double quotes, such as `group="Rim light"` or `options="off,soft glow,hard"`:

```glsl
@fs glow_fs
@property glow_color color group="Rim light"
@property glow_strength range=0,8 unit=lm group="Rim light"
@property glow_mode options=off,pulse,flicker
@property noise_texture group=Maps
layout(binding=1) uniform glow_params {
    vec4 glow_color;
    float glow_strength;
    int glow_mode;
};
layout(binding=0) uniform texture2D noise_texture;
// ...
@end
```

A property goes inside a stage or a block, like the tags of the types of textures, and a property in a block belongs to every stage that includes the block. The package keeps each name once, in the order the stages first give them, and a property names a member or a texture that some variant of each of its stages declares. A texture takes only `group`, a `mat4` member takes neither `range` nor `unit`, and a member with options takes no range. An attribute that does not exist, an attribute given twice, a value that does not fit its attribute, and two properties of one name with different attributes, in one stage or in two, are errors.

## Variants

A variant compiles a program once more with some names defined for the C preprocessor. The source declares its variants itself, with features and groups of features, so every variant has a deterministic name and key, and no build script lists them.

A feature is a name for a set of defines, which `@feature` declares with the name and the defines, each defined as `1`. A source declares at most 64 features, and the place of each one in the order of the declarations is its bit in the key of a variant. Files that `@include` reads declare features too, at the place of their `@include`, so a library such as a material library keeps its features with its code.

```glsl
@feature batch HAYLEN_BATCH
@feature lit HAYLEN_LIT
@feature maps HAYLEN_MAPS HAYLEN_UV
```

The tag `@variants` takes a program and its groups, and every pick of one choice from each group is a variant:

| Group | Picks |
| --- | --- |
| `name` | The feature in every variant, which the name of the variant leaves out, such as the kind of draw of a stage that several programs share. |
| `[a\|b c]` | No feature, `a`, or `b` and `c`. |
| `(a\|b c)` | `a`, or `b` and `c`. |

```glsl
@variants sprite [batch] [lit]
@variants mesh3d (lit) [uv|maps|normal maps] [shadows]
```

A variant takes the name of its program followed by `_` and the name of every feature that an optional or required group picks, in the order the source declares the features, so `@variants sprite [batch] [lit]` gives `sprite`, `sprite_lit`, `sprite_batch` and `sprite_batch_lit`. Its key holds the bits of every feature it takes, also the features that its name leaves out, and its defines are the defines of those features. A program can have several `@variants` tags, whose variants add up, and two variants of one program with the same features, or two programs with the same name, are an error. A `@variants` tag whose program is `*` gives its variants to every program of the file and of the files it includes that has no `@variants` tag of its own, so a library declares the variants of every program that includes it:

```glsl
@variants * [batch|text|mesh|shape] [lit]
```

A program without variants compiles once under its own name, without defines, with the key 0. The stages test the defines with the preprocessor:

```glsl
#ifdef HAYLEN_LIT
layout(binding=1) uniform texture2D normal_texture;
#endif
```

## Targets

The compiler translates every program for every target, or for the targets that `--target` names:

| Target | Language | Uniform blocks | Storage buffers | Textures | Samplers |
| --- | --- | --- | --- | --- | --- |
| `msl-macos` | Metal Shading Language 2.0 for macOS | `[[buffer(n)]]`, with `n` counted from 0 in each stage in the order of the slots | `[[buffer(n)]]`, with `n` counted on after the uniform blocks of the stage in the order of the slots | `[[texture(n)]]`, with `n` counted from 0 in each stage in the order of the slots | `[[sampler(n)]]`, with `n` counted from 0 in each stage in the order of the slots |
| `msl-ios` | Metal Shading Language 2.0 for iOS | The same as `msl-macos` | The same as `msl-macos` | The same as `msl-macos` | The same as `msl-macos` |
| `msl-ios-simulator` | Metal Shading Language 2.0 for the iOS simulator | The same as `msl-macos` | The same as `msl-macos` | The same as `msl-macos` | The same as `msl-macos` |
| `hlsl5` | HLSL for shader model 5.0 | `register(bn)`, with `n` counted from 0 in each stage in the order of the slots | A `ByteAddressBuffer` at `register(t(32 + slot))` | `register(tslot)` | `register(sslot)` |
| `glsl430` | GLSL 4.30 | One `layout(std140) uniform <block>` block without a binding, which a renderer binds by its name | `layout(binding=slot, std430) readonly buffer` | One `sampler2D` or other combined sampler named `<texture>_<sampler>` for each pair | Combined with the textures |
| `glsl300es` | GLSL ES 3.00, GLSL ES 3.10 for a program with a multisampled texture, or GLSL ES 3.20 for a program with a cube array texture | The same as `glsl430` | None, since its stages compile without `HAYLEN_STORAGE_BUFFERS` | The same as `glsl430` | Combined with the textures |
| `glsl310es` | GLSL ES 3.10, or GLSL ES 3.20 for a program with a cube array texture | The same as `glsl430` | The same as `glsl430` | The same as `glsl430` | Combined with the textures |
| `wgsl` | WGSL | `@group(0) @binding(slot)` | `@group(1) @binding(32 + slot)` with `var<storage, read>` | `@group(1) @binding(slot)` | `@group(1) @binding(64 + slot)` |
| `spirv` | SPIR-V 1.0 for Vulkan 1.1 | `layout(set=0, binding=slot)` | `layout(set=1, binding=32 + slot)` | `layout(set=1, binding=slot)` | `layout(set=1, binding=64 + slot)` |

The Metal targets read vertex inputs through `[[stage_in]]` with `[[attribute(location)]]`, so the vertex buffers bind wherever the vertex layout of the pipeline puts them. The HLSL target gives every vertex input the semantic `TEXCOORD` with its location as the index. Its `dFdx`, `dFdy` and `fwidth`, and their fine forms, take the fine derivatives of Direct3D, `ddx_fine` and `ddy_fine`, since the plain derivatives of shader model 5.0 are coarse while the other graphics APIs compute them for every pixel. The coarse forms stay coarse. The GLSL targets keep the names of the vertex inputs and the depth of clip space from 0 to 1 that the source writes, as every target does, which a GPU device of OpenGL takes through clip control, or through projections built for the range of -1 to 1 where its driver has no clip control. GLSL ES 3.00 has no cube arrays, so the `glsl300es` target writes both stages of a program that declares a `textureCubeArray` in either stage, in any of its forms, as GLSL ES 3.20 with `#version 320 es`, where cube arrays are part of the language and need no extension, a program that declares a `texture2DMS` and no cube array as GLSL ES 3.10 with `#version 310 es`, where multisampled textures are part of the language, and every other program as GLSL ES 3.00 with `#version 300 es`. Both stages of a program take the same version, since OpenGL ES links only stages of one version, and GLSL ES 3.20 also gives the outputs of the vertex stage and the inputs of the fragment stage their locations. An OpenGL ES device runs a program of GLSL ES 3.10 only from OpenGL ES 3.1 on and one of GLSL ES 3.20 only on OpenGL ES 3.2, and WebGL2 runs neither. The `glsl310es` target serves the OpenGL ES devices that read storage buffers in both stages, so it compiles with `HAYLEN_STORAGE_BUFFERS` and writes every program as GLSL ES 3.10, or as GLSL ES 3.20 for a program that declares a cube array texture. The WGSL target lets derivatives run in control flow that differs between invocations, as GLSL does, and fetches the samples of a multisampled texture from the texture alone, since WGSL combines no sampler with it. Its textures of the sample type `depth` are depth textures, also those that a stage reads with `texelFetch` through a sampler that does not compare, since WebGPU binds a texture of that sample type only to a depth texture of WGSL. Its `dFdx`, `dFdy` and `fwidth`, and their fine forms, become `dpdxFine`, `dpdyFine` and `fwidthFine`, since the plain derivatives of WebGPU may be coarse, and the coarse forms stay coarse. The SPIR-V target holds the modules that glslang writes, with the vertex inputs at their locations and the clip space of the source, which a Vulkan device draws upright with a viewport of negative height.

A vertex stage of a program that draws points writes their size to `gl_PointSize`, which Metal, Vulkan and OpenGL read. The HLSL and WGSL targets leave it out, since Direct3D and WebGPU draw every point one pixel wide.

## Errors

The compiler reports every error as a line with the file, the line and the column where it is, followed by a sentence that says what is wrong:

```text
lib/common.glsl:4:20: error: Undeclared identifier ("undefined_name").
shader.glsl:15:18: error: The stage "main_fs" is a fragment stage, but the second name of "@program" is the vertex stage.
```

The place is always the one of the file that holds the code, also for code that a block pastes into a stage from another file. Errors of GLSL come from glslang, whose messages the compiler writes as sentences with the token they are about in parentheses. Errors that belong to a whole file, such as a file without programs or a file that cannot be read, name only the file.

The compiler reports the errors of the tags of every file first, then the errors of every stage, and then the errors of the targets, and it writes no package while there are errors.

## What the language leaves out

The language covers what the programs of a renderer read, so these parts of GLSL are errors:

- Storage buffers that a stage writes, their length, members that are structures and descriptor sets on them, and storage images and push constants.
- Combined samplers such as `sampler2D` in a declaration, since textures and samplers are separate objects that the stage combines where it samples.
- Arrays of textures or samplers, multisampled textures and 1D textures.
- Descriptor sets, since bindings alone place every resource.
- Input and output blocks.
- Uniform block members of other types than the ones above, such as `mat3`, `uint` or structures.

## The command line

```text
haylen-shaderc <input.glsl> --output <file.shader> [--include <dir>]... [--target <name>]... [--metal-library <target>=<sdk>,<triple>]... [--port-from <target>] [--port-command <argument>]...
```

| Option | Meaning |
| --- | --- |
| `--output <file>` | The package to write. |
| `--include <dir>` | A folder where `@include` looks for files after the folder of the file that includes them. Repeat it for more folders. |
| `--target <name>` | Compiles for this target only. Repeat it for more targets. Without it, every target compiles. |
| `--metal-library <target>=<sdk>,<triple>` | Compiles every source of a Metal target into a Metal library with the toolchain of Xcode, which `xcrun -sdk <sdk> metal -target <triple>` runs, such as `msl-macos=macosx,air64-apple-macos12.0`, and stores it next to the source in the package. Repeat it for more Metal targets. It needs the Metal toolchain of Xcode, which runs only on macOS. |
| `--port-command <argument>` | An argument of the shader tool of a port of Haylen. The compiler runs the tool once for every distinct code of the target that `--port-from` names, with the file of the code and the file to write after the arguments, and gives every program the target `port` with the code the tool wrote and the stages and bindings of the target it read. Repeat it for every argument of the tool. |
| `--port-from <target>` | The target whose code the shader tool of the port reads, `spirv` when it is not given. |
| `--help` | Shows the usage. |
| `--version` | Shows the version. |

The command compiles the variants and the targets in parallel and writes the package to a temporary file next to the output, which then replaces the output at once, so a reader never sees half a package. The same source and the same options always give the same bytes. The command exits with 0 when it writes the package, with 1 when the source does not compile or the package cannot be written, and with 2 when the arguments are wrong.
