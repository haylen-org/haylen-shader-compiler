# 🖋️ The Haylen shader language

The Haylen shader language is GLSL 4.50 with a few tags around it. You write the vertex, fragment and compute stages of your shaders once, in the GLSL dialect that SPIR-V compilers read, with separate `texture2D` and `sampler` objects and a `layout(binding=N)` on every uniform block, storage buffer, texture, sampler and storage image. The tags split one file into stages, make programs of the stages, share code between stages and files, and describe textures and samplers. The command `haylen-shaderc` compiles a source into a Haylen shader package with code for Metal, HLSL, desktop GLSL, GLSL ES, WGSL and SPIR-V, which [the format guide](format.md) describes.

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
| `@cs <name>` | Outside sections | Starts a compute stage. |
| `@block <name>` | Outside sections | Starts a block of code that stages and other blocks include. |
| `@end` | Inside a section | Ends the stage or block that is open. |
| `@include <path>` | Outside sections | Reads the tags of another file. |
| `@include_block <name>` | Inside a section | Pastes a block where the tag is. |
| `@program <name> <vertex stage> <fragment stage>` | Outside sections | Pairs a vertex stage and a fragment stage into a render program. |
| `@program <name> <compute stage>` | Outside sections | Makes a compute program of a compute stage. |
| `@feature <name> <define>...` | Outside sections | Declares a feature of variants and the defines it compiles with. |
| `@constant <name> <constant>` | Outside sections | Declares a feature of variants and the boolean constant that the code reads, true in the variants that take it. |
| `@switch <name> <constant>` | Outside sections | Declares a part of the code that a device leaves out of a program as it makes it, and the boolean constant that guards the part. |
| `@variants <program> <group>...` | Outside sections | Declares the variants of a program, or with `*` of every program without variants of its own. |
| `@attributes <feature>...` | Outside sections | Names the features of the attributes that a mesh may lack, once for all the files of a source. |
| `@sample_type <texture> <type>` | Inside a section | Sets the sample type of a texture. |
| `@sampler_type <sampler> <type>` | Inside a section | Sets the type of a sampler. |
| `@property <name> <attribute>...` | Inside a section | Describes a member of a uniform block or a texture for the inspectors and editors of materials. |
| `@requires <requirement> [feature=<feature>]` | Inside a section | Declares that the stage, or every stage that includes the block, needs `subgroups`, `multiview` or `tileread`, in every variant or only in the variants that take the feature. |

Stages and blocks are the sections of a file. Outside sections a file holds only tags, comments and empty lines, so code outside a section is an error, since it would never compile.

Names of stages, blocks and programs are identifiers: they start with a letter or an underscore and go on with letters, digits and underscores. Stages share one set of names, blocks have another and programs a third, so a block may take the name of a stage.

## Stages

The tags `@vs`, `@fs` and `@cs` start a vertex stage, a fragment stage and a compute stage, and `@end` closes them. Everything between the tags is the GLSL of the stage, with a `void main()` function as its entry point. The compiler puts `#version 450` in front of every stage itself, so a stage never starts with a `#version` directive.

```glsl
@vs fullscreen_vs
out vec2 uv;

void main() {
    uv = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0;
    gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
}
@end
```

A vertex stage reads the index of its vertex in `gl_VertexIndex` and the index of its instance in `gl_InstanceIndex`. In a draw that starts at the instance 0, `gl_InstanceIndex` counts the instances from 0 on every target.

The value is defined only for those draws, because the targets differ in a draw that starts at a later instance. SPIR-V, Metal and WGSL count from that instance on, while HLSL, DXIL and GLSL still count from 0. A shader for such draws reads a vertex attribute that steps once for each instance, which every graphics API moves to the first instance of the draw:

```glsl
@vs instance_vs
in vec2 corner;
in vec2 instance_offset;

void main() {
    gl_Position = vec4(corner + instance_offset, 0.0, 1.0);
}
@end
```

A stage compiles only when a program uses it, so a file may hold stages that only some programs, or none, use.

## Programs

The tag `@program` makes a program under a name, which is the name the program takes in the package. With two stages it pairs a vertex stage with a fragment stage into a render program, which draws, and with one stage it makes a compute program of a compute stage, which a renderer dispatches. A file declares at least one program, and the stages may come before or after the tag. One stage may serve several programs.

```glsl
@program composite fullscreen_vs composite_fs
@program filter fullscreen_vs filter_fs
@program blur blur_cs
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

The stages of a render program pass values from one to the other through inputs and outputs, while a compute stage has none of its own and reads the built-in values of GLSL, such as `gl_GlobalInvocationID`. Inputs and outputs need no locations in the source, since the compiler gives them their locations:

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

## Precision

A float takes 32 bits, on every target and in every stage. The GPU of a phone can do much of its math in 16 bits, which takes half the registers. The word `mediump` in front of a type tells the compiler that a value may take 16 bits:

```glsl
mediump vec3 shade(mediump vec3 color, mediump vec3 normal, mediump vec3 toward) {
    mediump float facing = max(dot(normal, toward), 0.0);
    return color * facing;
}
```

It goes on variables, on the parameters and the results of functions, and on the inputs and the outputs of stages. The result of an operation is `mediump` when all of its operands are. A value of one precision may go into a variable or a parameter of the other, which converts it.

What the word does depends on the target:

| Target | What `mediump` does |
| --- | --- |
| `msl-macos`, `msl-ios` and `msl-ios-simulator` | The math of the floats takes the type `half`. The inputs, the outputs, the uniform blocks and what a texture returns stay `float`, and the values convert where both meet. |
| `glsl300es` and `glsl310es` | The word stays in the code, and the driver chooses the size. |
| `spirv` | The results carry the decoration `RelaxedPrecision`, and the driver chooses the size. |
| `hlsl5`, `dxil`, `glsl430` and `wgsl` | Nothing. The code is the one without the word. |

A float of 16 bits has about three decimal digits, ends at 65504 and loses what is smaller than about 0.00000006. These rules keep an image right:

- Use `mediump` for colors, weights, roughness and the sums of light.
- Leave the normal and the directions of a sharp highlight at 32 bits. The highlight lives where their dot product is almost 1, and 16 bits have few steps there, so the brightness of the highlight comes out wrong.
- Leave positions, depths, texture coordinates, times, matrices and light without a bound at 32 bits.
- Look at the square of a small number and at a small constant that keeps a division from zero. In 16 bits `0.0001 * 0.0001` is `0.0`.
- Compare the image with and without the word on a device that takes it, since a device with 32 bits alone shows no difference.

An integer may take `mediump` too, which only GLSL ES and SPIR-V pass on.

## Uniform blocks

A uniform block holds the values that the program reads for a draw. Every uniform block has a binding from 0 to 7, which is its slot. Both stages of a render program may read one block at one slot when they declare it the same way, with the same name and the same members, such as through a `@block` that both include. The reflection then lists the block once with both stages, and a GPU device binds it to both. Two blocks at one slot with other names or other members are an error, and so are two blocks of one stage at one slot. The members of a block follow the std140 layout, and the block takes whole vectors of 16 bytes, so the size of a block is the end of its last member rounded up to a multiple of 16. The reflection marks each member whose value reaches an output of the stage, a storage buffer, a storage image or a `discard`, through any variable, structure, function and branch, so a renderer knows which values a program depends on, such as whether a program reads the time. A member that a stage only copies into a field that nothing reads stays unmarked, and so does one that only code after a branch that a constant rules out reads. The marks follow the values without computing them, so a member that another value replaces, or that the code multiplies by a constant zero, may be marked too, and a member that the stage reads always is.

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

A storage buffer holds data that a stage reads by index, such as the records of the instances of a draw or the lights of a scene, in a buffer far larger than a uniform block. Vertex and fragment stages only read storage buffers, so every storage buffer of theirs is a `readonly buffer`, while a compute stage also writes them, as [Compute stages](#compute-stages) describes. Every storage buffer has a binding from 0 to 7, which is its slot, and no two storage buffers of a program share a slot, whichever stage declares them. The members follow the std430 layout, and the last member may be an array without a size, whose length is the rest of the buffer that the renderer binds.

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

OpenGL ES 3.0 and WebGL2 have no storage buffers, so the compiler compiles the stages of every target but `glsl300es` with the name `HAYLEN_STORAGE_BUFFERS` defined as `1`, and the stages of `glsl300es` without it. A compute stage always reads storage buffers and never compiles for `glsl300es`, so it needs no test of the name. A stage declares its storage buffers and the code that reads them inside `#ifdef HAYLEN_STORAGE_BUFFERS` and keeps other code for the devices without storage buffers in the `#else` branch, such as a texture of data that it reads with `texelFetch`. A storage buffer that a stage of the `glsl300es` target would still read is an error that names the stage and the buffer. A program whose stages never name `HAYLEN_STORAGE_BUFFERS` compiles once for every target.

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

Textures bind from 0 to 31 and samplers from 0 to 11, and no two textures, or two samplers, of a program share a slot. Every pair of a texture and a sampler that a stage combines becomes a texture sampler pair of the program, named after the texture and the sampler joined by an underscore, such as `color_texture_color_sampler`.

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

### Stream frames

A stream frame is an image that a video, a camera or another stream of the device hands a program, often in two planes, the luma and the chroma, which a conversion turns into colors. A stage declares it with the type `textureFrame` on a line of its own, with the slot of its texture, the slot of the texture of its chroma and the slot of its conversion block, and reads it only through `haylen_sampleFrame`, which takes the frame, a sampler and the coordinates and gives the color of the frame at its base level:

```glsl
@fs video_fs
layout(binding = 0, chroma = 1, conversion = 2) uniform textureFrame video;
layout(binding = 0) uniform sampler video_sampler;
in vec2 uv;
out vec4 frag_color;

void main() {
    frag_color = haylen_sampleFrame(video, video_sampler, uv);
}
@end
```

Each target reads the frame the way its graphics API binds the images of a stream:

| Targets | What the frame becomes |
| --- | --- |
| Metal, `hlsl5` and the GLSL targets | The texture of the luma, or of the single plane of a frame that holds its colors, at the slot of the frame, the texture `<name>_chroma` of the chroma at the slot of `chroma`, and the uniform block `<name>_conversion` at the slot of `conversion`, whose `vec4` members `red`, `green` and `blue` are the rows of the matrix that turns the luma, the chroma and 1 into each color, with the offsets of the range in their last column, and whose `int` member `planes` is 1 for a frame of one plane, which `haylen_sampleFrame` gives as it is, and 2 for a frame of two planes. |
| `spirv` | A combined image sampler at the slot of the frame, which a Vulkan device makes with the sampler of the conversion of the frame, so the sampler that `haylen_sampleFrame` takes goes unused. |
| `wgsl` | An external texture at the slot of the frame, which WebGPU samples at its base level and clamped to its edge with the conversion of the frame. |

The reflection lists the frames of every program with the slots that they take on its target, as [the format](format.md#frames) describes, so a device binds the planes of one frame image. A program that samples a stream only in some variants declares the frame and reads it inside the code of a feature, such as `#ifdef HAYLEN_FRAME` of `@feature frame HAYLEN_FRAME`. A line that names `textureFrame` in another form, a second frame of the same name in a stage, a frame whose chroma takes the slot of its texture and a name of a frame outside the first argument of `haylen_sampleFrame` are errors.

## Compute stages

A compute stage runs in workgroups of invocations, which a renderer dispatches by the count of workgroups along each dimension. The stage declares the size of its workgroups with `layout(local_size_x = X, local_size_y = Y, local_size_z = Z) in;`, where a dimension that it leaves out has the size 1, and the reflection of the package holds the size, so a renderer reads it without the source. A workgroup is at most 128 by 128 by 64 and runs at most 128 invocations, which OpenGL ES 3.1 and Vulkan guarantee every device, so a stage with larger workgroups is an error, and so is a size that a specialization constant gives, such as `local_size_x_id`.

```glsl
@cs blur_cs
layout(local_size_x = 8, local_size_y = 8) in;
layout(binding=0) uniform blur_params {
    vec4 weights;
};
layout(binding=0) uniform texture2D source_texture;
layout(binding=0) uniform sampler source_sampler;
layout(binding=0, rgba8) uniform writeonly image2D blurred_image;
layout(binding=0) buffer blur_counts {
    uint written;
};
shared vec4 row[64];

void main() {
    ivec2 pixel = ivec2(gl_GlobalInvocationID.xy);
    row[gl_LocalInvocationIndex] = texelFetch(sampler2D(source_texture, source_sampler), pixel, 0);
    barrier();
    vec4 color = row[gl_LocalInvocationIndex] * weights.x + row[(gl_LocalInvocationIndex + 1u) % 64u] * weights.y;
    imageStore(blurred_image, pixel, color);
    atomicAdd(written, 1u);
}
@end

@program blur blur_cs
```

A compute stage reads uniform blocks, textures and samplers as the other stages do, with an explicit level of detail, such as `texelFetch` or `textureLod`, since a compute stage has no derivatives. It reads and writes storage buffers: a `buffer` that it reads and writes, a `readonly buffer` that it only reads and a `writeonly buffer` that it only writes, which the reflection tells apart. It changes the `uint` and `int` members of its storage buffers with the atomic functions of GLSL, such as `atomicAdd`, `atomicMin` and `atomicCompSwap`, and the invocations of a workgroup share `shared` variables, which they order with `barrier()`.

A storage image is an image that a compute stage writes by pixel with `imageStore`. It is an `image2D`, an `image2DArray` or an `image3D`, with an `i` or a `u` in front for integers, with a binding from 0 to 7, which is its slot, and no two storage images of a program share a slot. Every storage image names its format in its layout, one of `rgba32f`, `rgba16f`, `r32f`, `rgba8`, `rgba8_snorm`, `rgba32ui`, `rgba16ui`, `rgba8ui`, `r32ui`, `rgba32i`, `rgba16i`, `rgba8i` or `r32i`, the formats that every graphics API with compute stages stores. A `writeonly` image takes any of them. An image without `writeonly` is read with `imageLoad` and written, which OpenGL ES 3.1, Direct3D 11 and WebGPU allow only in the formats of one 32-bit channel, so it takes `r32f`, `r32ui` or `r32i`:

```glsl
layout(binding=1, r32ui) uniform uimage2D hits_image;

void count_hit(ivec2 pixel) {
    uint hits = imageLoad(hits_image, pixel).x;
    imageStore(hits_image, pixel, uvec4(hits + 1u));
}
```

A `readonly` image is an error, since a stage reads an image through a texture and a sampler with `texelFetch`, and so are storage images in vertex and fragment stages. WebGPU has no atomic functions on images, so `imageAtomicAdd` and the other atomic functions of images are errors too, and a stage that counts or adds by pixel keeps the values in a storage buffer and changes them with the atomic functions of storage buffers.

OpenGL ES 3.0 and WebGL2 have no compute stages, so a compute program compiles for every target but `glsl300es` and the package holds no code of `glsl300es` for it. A source with a compute program that compiles only for `glsl300es` is an error.

## Requirements

The tag `@requires` declares that a stage needs a capability that only some devices have, so the package records it with the program and a GPU device without it refuses the program with a sentence instead of drawing it wrong. A stage takes the requirements of its own tags and of the blocks it includes, and a program takes those of its stages. The requirements are these:

| Requirement | Stages | What the stage reads |
| --- | --- | --- |
| `subgroups` | Fragment and compute stages | The subgroup functions of GLSL, such as `subgroupAdd`, `subgroupMax`, `subgroupBallot`, `subgroupBroadcastFirst`, `subgroupElect`, `subgroupAll` and `subgroupShuffle`, with `gl_SubgroupSize` and `gl_SubgroupInvocationID`. |
| `multiview` | Vertex stages | The view index `gl_ViewIndex` of a pass that draws two views at once, such as the two eyes of a headset, which the vertex stage hands the fragment stage as a `flat` output when it needs it. |
| `tileread` | Fragment stages | The colors that the attachments of the pass hold at the pixel that the stage draws, through [tile inputs](#tile-inputs). |

```glsl
@cs sum_cs
@requires subgroups
layout(local_size_x = 64) in;
layout(binding=0) buffer values_buffer {
    float values[];
};

void main() {
    float total = subgroupAdd(values[gl_GlobalInvocationID.x]);
    if (subgroupElect()) {
        values[gl_GlobalInvocationID.x] = total;
    }
}
@end

@program sum sum_cs
```

A requirement with `feature=` applies only to the variants that take the feature, so one source keeps variants that need a capability next to variants that run everywhere, such as the variants of a mesh that draw one view and those that draw two views at once:

```glsl
@feature stereo HAYLEN_STEREO

@vs mesh_vs
@requires multiview feature=stereo
in vec3 position;
layout(binding=0) uniform view_params {
    mat4 view_projections[2];
};
void main() {
#ifdef HAYLEN_STEREO
    mat4 view_projection = view_projections[gl_ViewIndex];
#else
    mat4 view_projection = view_projections[0];
#endif
    gl_Position = view_projection * vec4(position, 1.0);
}
@end

@variants mesh [stereo]
```

The feature is one that `@feature` declares, in the file or in a file that it includes, and the requirements of a variant are those of its stages that apply to its features, which the package records with the variant.

A variant holds the code of the targets whose language has its requirements, which the section on targets lists, and a source with a variant that no target that compiles has is an error that names the variant and what each target lacks. A requirement on a stage of another kind, or a name that is no requirement, is an error too. The functions of subgroups that a language lacks, such as the scans of the minimum and the maximum, which WGSL has no form of, fail with the error of the translator of that target.

### Tile inputs

A tile input is a color attachment of the pass that a fragment stage reads at the pixel it draws, before its own color blends over it. A GPU that draws in tiles hands the color over from the memory of the tile, so a stage that works on the image of its own pass, such as one that weighs the samples of a multisampled image before the hardware resolves them, needs neither a second pass nor a copy of the image. The stage declares a `subpassInput` and reads it with `subpassLoad`, or a `subpassInputMS` whose samples it reads one by one, with an `i` or a `u` in front for an attachment of integers:

```glsl
@fs weigh_fs
@requires tileread
layout(input_attachment_index=0, binding=0) uniform subpassInputMS light;
out vec4 frag_color;
void main() {
    vec4 color = subpassLoad(light, gl_SampleID);
    frag_color = vec4(color.rgb / (1.0 + max(color.r, max(color.g, color.b))), color.a);
}
@end
```

The `input_attachment_index` is the color attachment, from 0 to 3, the location of the output that writes it, and the binding, from 0 to 3, is the slot of the tile input. A stage reads its own sample alone, so the sample that `subpassLoad` takes is `gl_SampleID` itself and any other one is an error. Reading it makes the stage run once for each sample. A tile input in a stage without `@requires tileread` is an error, and so is one in a vertex or a compute stage.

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

A feature is a name for a set of defines, which `@feature` declares with the name and the defines, each defined as `1`. A source declares at most 64 features and switches together, and the place of each feature in the order of the declarations is its bit in the key of a variant. Files that `@include` reads declare features too, at the place of their `@include`, so a library such as a material library keeps its features with its code.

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

The command can leave variants out with `--without`, which names a feature: every variant that takes the feature does not compile, the others keep their names and keys, and a feature that the source does not declare leaves out nothing. This is how Haylen compiles a surface shader of an app with only the variants of the features of 3D that the app draws with:

```bash
haylen-shaderc rock.glsl --output rock.shader --include shaders/include --without skin --without morph
```

A program without variants compiles once under its own name, without defines, with the key 0. The stages test the defines with the preprocessor:

```glsl
#ifdef HAYLEN_LIT
layout(binding=1) uniform texture2D normal_texture;
#endif
```

### Attributes

A library that draws meshes often takes an attribute that some meshes lack, such as their vertex colors, behind a feature. The tag `@attributes` names these features, each with a vertex input of the same name:

```glsl
@feature color HAYLEN_COLOR
@feature tangent HAYLEN_TANGENT
@attributes color tangent
```

A shader that includes the library may read such an attribute in code while no variant of its package takes it, because its own `@variants` lines leave the feature out or because the command does with `--without`. The attribute then keeps the value that the library gives without it, and nothing in the code shows that a mesh brings another one. So the command looks for these attributes and keeps their bits in [`taken`](format.md#the-index) of the package, where the renderer that draws a mesh with the attribute finds them and names what is missing.

The command compiles some variants once more with the attributes for this, only to look at them, and the package never holds them. It walks back from what the fragment stage writes to the inputs of the vertex stage, so an attribute counts only when it reaches the image, and one that the library copies into a structure counts for nothing until the code of the shader reads it. Of the variants that agree on every feature that the code of the shader itself tests, it looks at the one with the most features. The code of the shader itself is everything outside the file of the tag and the files that it includes. A source whose variants take every attribute compiles nothing more, and so does a [material graph](material-graphs.md), whose variants name every attribute that it reads.

### Constants

A feature that only changes values or branches, and never what a stage declares, can be a constant instead of a define, which `@constant` declares with the name of the feature and the name of a boolean that the code reads. A variant that takes the feature reads the boolean as `true` and the others as `false`, and the feature is a bit of the keys like any other, so `@variants`, the names of the variants and `--without` treat it the same way:

```glsl
@constant fog HAYLEN_FOG

@fs scene_fs
// ...
void main() {
    vec3 color = shade();
    if (HAYLEN_FOG) {
        color = mix(color, fog_color.rgb, fog_amount());
    }
    frag_color = vec4(color, 1.0);
}
@end

@variants scene [fog]
```

The targets that specialize constants, `msl-macos`, `msl-ios`, `msl-ios-simulator`, `wgsl` and `spirv`, compile the boolean as a specialization constant, a function constant of Metal, an override of WGSL or a specialization constant of SPIR-V, whose id is the place of the feature among the features of the source, from 0, so the variants that differ only in constants share one code, which the device specializes when it makes the program of a variant, as [the package format](format.md#features) describes. A constant that no variant of the package takes, such as one that `--without` leaves out, is `false` in every program, so these targets compile its value too. The other targets compile the value of each variant into its code. Where the value compiles, the code leaves out the branch that never runs, with the functions and the tables that only this branch uses. Both forms cost nothing at run time on any target. Write a constant alone in its condition, and put any other test in an `if` inside it, such as `if (HAYLEN_FOG) { if (fog_mode.x > 0.5) { ... } }`, because a condition that joins a constant with a value of the draw keeps its branch in the code. The name of a constant is no define, so the preprocessor never sees it, and a directive such as `#ifdef HAYLEN_FOG` is an error, as is a name that a define of a feature or another constant already takes.

### Switches

A switch is a part of the code that a program can do without, such as a detail layer that the options of a material turn off. On a modest GPU, code that never runs still costs time, because the program keeps registers for it. A feature would leave the part out, but it doubles the variants of the source. A switch adds no variant and no key. The tag `@switch` declares it with its name and the name of a boolean that guards the part:

```glsl
@switch detail HAYLEN_DETAIL

@fs ground_fs
// ...
void main() {
    vec3 color = ground_color(uv);
    if (HAYLEN_DETAIL) {
        if (detail_strength > 0.0) {
            color *= detail_color(uv * detail_scale);
        }
    }
    frag_color = vec4(color, 1.0);
}
@end
```

The targets that specialize constants compile the boolean as a specialization constant, so the device decides about each part as it makes the program, and the compiler of the graphics API removes a part that is off. The other targets always hold the code with every part. So the image must be the same with the part and without it: a program turns a switch off only where the values of the draw already keep the part from changing anything, and the code inside the switch tests those values itself, as `detail_strength` does above.

- The package lists the names of its switches, and [the package format](format.md#switches) gives the id of each constant.
- A switch belongs to no variant, so `@variants`, `@attributes` and `--without` do not take it. Its name and its constant are taken like those of a feature.
- Write the constant alone in its condition, as for `@constant`. The preprocessor never sees it, so a directive such as `#ifdef HAYLEN_DETAIL` is an error.
- What only the part reads, such as a texture, stays in the reflection of the program, so a renderer binds the same resources with the part and without it.

## Targets

The compiler translates every program for every target, or for the targets that `--target` names:

| Target | Language | Uniform blocks | Storage buffers | Textures | Samplers | Storage images |
| --- | --- | --- | --- | --- | --- | --- |
| `msl-macos` | Metal Shading Language 2.0 for macOS, 2.1 for a stage that requires `subgroups` or 2.3 for a stage that requires `tileread` | `[[buffer(n)]]`, with `n` counted from 0 in each stage in the order of the slots, where a block that both stages read takes in both the first `n` that neither stage gave yet | `[[buffer(n)]]`, with `n` counted on after the uniform blocks of the stage in the order of the slots | `[[texture(n)]]`, with `n` counted from 0 in each stage in the order of the slots | `[[sampler(n)]]`, with `n` counted from 0 in each stage in the order of the slots | `[[texture(n)]]`, with `n` counted on after the textures of the stage in the order of the slots |
| `msl-ios` | Metal Shading Language 2.0 for iOS, 2.1 for a stage that requires `multiview` or 2.3 for a stage that requires `subgroups` | The same as `msl-macos` | The same as `msl-macos` | The same as `msl-macos` | The same as `msl-macos` | The same as `msl-macos` |
| `msl-ios-simulator` | The same as `msl-ios` for the iOS simulator | The same as `msl-macos` | The same as `msl-macos` | The same as `msl-macos` | The same as `msl-macos` | The same as `msl-macos` |
| `hlsl5` | HLSL for shader model 5.0 | `register(bn)`, with `n` counted from 0 in each stage in the order of the slots, where a block that both stages read takes in both the first `n` that neither stage gave yet | A `ByteAddressBuffer` at `register(t(32 + slot))` for a buffer that the stage only reads, and an `RWByteAddressBuffer` at `register(un)` for one that it writes, with `n` counted from 0 in each stage in the order of the slots | `register(tslot)` | `register(sslot)` | `register(un)`, with `n` counted on after the storage buffers that the stage writes in the order of the slots |
| `dxil` | DXIL of shader model 6.1, which DXC compiles from HLSL of shader model 6.1 and signs | The same as `hlsl5` | The same as `hlsl5` | The same as `hlsl5` | The same as `hlsl5` | The same as `hlsl5` |
| `glsl430` | GLSL 4.30 | One `layout(std140) uniform <block>` block without a binding, which a renderer binds by its name | `layout(binding=slot, std430) buffer` | One `sampler2D` or other combined sampler named `<texture>_<sampler>` for each pair | Combined with the textures | `layout(binding=slot)` |
| `glsl300es` | GLSL ES 3.00, GLSL ES 3.10 for a program with a multisampled texture, or GLSL ES 3.20 for a program with a cube array texture | The same as `glsl430` | None, since its stages compile without `HAYLEN_STORAGE_BUFFERS` | The same as `glsl430` | Combined with the textures | None, since it runs no compute programs |
| `glsl310es` | GLSL ES 3.10, or GLSL ES 3.20 for a program with a cube array texture | The same as `glsl430` | The same as `glsl430` | The same as `glsl430` | Combined with the textures | The same as `glsl430` |
| `wgsl` | WGSL | `@group(0) @binding(slot)` | `@group(1) @binding(32 + slot)` with `var<storage, read>` for a buffer that the stage only reads, and `var<storage, read_write>` for one that it writes | `@group(1) @binding(slot)` | `@group(1) @binding(64 + slot)` | `@group(1) @binding(40 + slot)` |
| `spirv` | SPIR-V 1.0 for Vulkan 1.1, or SPIR-V 1.3 for a stage that requires `subgroups` | `layout(set=0, binding=slot)` | `layout(set=1, binding=32 + slot)` | `layout(set=1, binding=slot)` | `layout(set=1, binding=64 + slot)` | `layout(set=1, binding=40 + slot)` |

The Metal targets read vertex inputs through `[[stage_in]]` with `[[attribute(location)]]`, so the vertex buffers bind wherever the vertex layout of the pipeline puts them. The HLSL target gives every vertex input the semantic `TEXCOORD` with its location as the index. Its `dFdx`, `dFdy` and `fwidth`, and their fine forms, take the fine derivatives of Direct3D, `ddx_fine` and `ddy_fine`, since the plain derivatives of shader model 5.0 are coarse while the other graphics APIs compute them for every pixel. The coarse forms stay coarse. The GLSL targets keep the names of the vertex inputs and the depth of clip space from 0 to 1 that the source writes, as every target does, which a GPU device of OpenGL takes through clip control, or through projections built for the range of -1 to 1 where its driver has no clip control. GLSL ES 3.00 has no cube arrays, so the `glsl300es` target writes both stages of a program that declares a `textureCubeArray` in either stage, in any of its forms, as GLSL ES 3.20 with `#version 320 es`, where cube arrays are part of the language and need no extension, a program that declares a `texture2DMS` and no cube array as GLSL ES 3.10 with `#version 310 es`, where multisampled textures are part of the language, and every other program as GLSL ES 3.00 with `#version 300 es`. Both stages of a program take the same version, since OpenGL ES links only stages of one version, and GLSL ES 3.20 also gives the outputs of the vertex stage and the inputs of the fragment stage their locations. An OpenGL ES device runs a program of GLSL ES 3.10 only from OpenGL ES 3.1 on and one of GLSL ES 3.20 only on OpenGL ES 3.2, and WebGL2 runs neither. The `glsl310es` target serves the OpenGL ES devices that read storage buffers in both stages, so it compiles with `HAYLEN_STORAGE_BUFFERS` and writes every program as GLSL ES 3.10, or as GLSL ES 3.20 for a program that declares a cube array texture. The WGSL target lets derivatives run in control flow that differs between invocations, as GLSL does, and fetches the samples of a multisampled texture from the texture alone, since WGSL combines no sampler with it. Its textures of the sample type `depth` are depth textures, also those that a stage reads with `texelFetch` through a sampler that does not compare, since WebGPU binds a texture of that sample type only to a depth texture of WGSL. Its `dFdx`, `dFdy` and `fwidth`, and their fine forms, become `dpdxFine`, `dpdyFine` and `fwidthFine`, since the plain derivatives of WebGPU may be coarse, and the coarse forms stay coarse. The SPIR-V target holds the modules that glslang writes, with the vertex inputs at their locations and the clip space of the source, which a Vulkan device draws upright with a viewport of negative height.

Every target translates a stage without the code that changes no output of the stage, such as a value that only some variants read, a variable that nothing reads, a call whose result nothing reads of a function that writes nothing outside its own variables, ends no invocation and waits for no other, or a vertex output that the fragment stage leaves out, so the generated code holds no variable without a reader and compiles without warnings, which the Metal libraries of `--metal-library` check by compiling with every warning an error. A uniform block, a storage buffer, a texture, a sampler or a storage image that the stages never read stays in the reflection and leaves the code.

GLSL ES 3.00 lacks some functions of GLSL 4.50: `packUnorm4x8`, `packSnorm4x8` and their `unpack` forms, `bitCount`, `bitfieldExtract`, `bitfieldInsert`, `bitfieldReverse`, `findLSB`, `findMSB`, `frexp`, `ldexp`, `uaddCarry`, `usubBorrow`, `umulExtended` and `imulExtended`. GLSL ES 3.10 has them all. A stage that calls one in GLSL ES 3.00 is an error at the line of the call. Keep such a call inside `#ifdef HAYLEN_STORAGE_BUFFERS` and give `glsl300es` other code.

The compilers of OpenGL ES on some devices compile a `continue` and a `return` inside a loop wrong, such as one that ends the loop for a pixel that takes the `continue`. The targets `glsl300es` and `glsl310es` therefore write every `continue` as a flag that the rest of the pass through the loop tests, and every `return` inside a loop as a flag and a value that leave every loop and switch around it with `break`, followed by the `return` after them. The compiler of Direct3D 11 refuses a `continue` inside a `switch`, so `hlsl5` takes the same form for a stage that holds one. The other targets keep the loops as the source writes them, and a source without such loops compiles once for every target.

```glsl
for (int index = 0; index < count; ++index) {
    if (weights[index] == 0.0) {
        continue;
    }
    total += weights[index];
}
```

The loop above reaches the targets of OpenGL ES as this code:

```glsl
for (int index = 0; index < count; index++)
{
    haylen_loop_continued = false;
    if (weights[index] == 0.0)
    {
        haylen_loop_continued = true;
    }
    if (!haylen_loop_continued)
    {
        total += weights[index];
    }
}
```

Every target writes a compute stage as the compute function of its language with the size of its workgroups, which the compute stages of `glsl430` and `glsl310es` take as GLSL 4.30 and GLSL ES 3.10 have them, the HLSL target with the profile `cs_5_0` and a Metal target as a kernel, whose workgroups a Metal device dispatches with the size of the reflection.

The language of each target has the requirements of the programs this way:

| Target | `subgroups` | `multiview` | `tileread` |
| --- | --- | --- | --- |
| `msl-macos`, `msl-ios` and `msl-ios-simulator` | The functions of SIMD groups | Every instance drawn once for each view, with the first view and the count of views in the view mask buffer at `[[buffer(24)]]` and the view in the layer of the attachments | An input with `[[color(n)]]`, where `n` is the color attachment, which the GPUs of Apple have |
| `hlsl5` | None, since shader model 5.0 has no wave functions | None | None |
| `dxil` | The wave functions of shader model 6.0 | `SV_ViewID` of shader model 6.1, with every instance drawn once for each view of the view instancing of Direct3D 12 | None |
| `glsl430`, `glsl300es` and `glsl310es` | None, since few OpenGL drivers have the subgroup extension and the translation for OpenGL keeps only some of its functions | `GL_OVR_multiview2` with `num_views = 2` | None |
| `wgsl` | `enable subgroups`, which a WebGPU device with the feature `subgroups` runs, with the functions allowed in control flow that differs between invocations, as GLSL allows them | None | None |
| `spirv` | The subgroup operations of SPIR-V 1.3 | The capability `MultiView` | An input attachment at `layout(set=1, binding=48 + slot)`, with the color attachment as its `InputAttachmentIndex` |

A vertex stage of a program that draws points writes their size to `gl_PointSize`, which Metal, Vulkan and OpenGL read. The HLSL and WGSL targets leave it out, since Direct3D and WebGPU draw every point one pixel wide.

## Source maps

The option `--source-map` writes the file and the line of every statement of the source into the code of the targets, so the frame captures of GPU tools show the source of the shader. The SPIR-V modules hold the names of their variables and members and the text of the source with an `OpLine` for every instruction, while without the option they hold no debug information, the Metal and HLSL code holds a `#line` directive with the line and the file before every statement that starts another line, the DXIL containers hold the debug information that DXC writes from those directives, which names an included file by its path from the folder of the input or from the include folder that holds it, and the Metal libraries of `--metal-library` hold their line tables and their source. GLSL and WGSL have no line directives that their drivers read, so their code holds none. The compiler gives every line its file and its number, so a source that holds a `#line` directive of its own does not compile. A package with source maps is larger, so the engine builds them only into the packages of a Debug build.

```text
haylen-shaderc sprite.glsl --output sprite.shader --source-map
```

## The stage cache

A source with many variants compiles thousands of stages, and most changes reach a few of them. The option `--cache` names a folder where the command keeps the slow steps of every distinct stage: what it declares, its SPIR-V without the code that changes no output, with its reflection, its translation for each target, its DXIL container, its Metal library and the bytecode of its HLSL. The next compilation takes from the folder every step whose inputs are the same, and runs the others. The folder keeps the whole package too, so a command whose files and options did not change only writes it again. Without `--source-map` a package holds no lines, so the same goes for a change of comments and empty lines alone, besides in a file that names `__LINE__` or ends a line with a backslash.

```text
haylen-shaderc rock.glsl --output rock.shader --cache build/shader-stages
```

- An entry is found by everything that decides it: the code that the step reads, the target with its bindings and options, the versions of the Metal compiler and of the SDK for a Metal library, the build of the shader compiler of Windows for the bytecode of HLSL, and the digest of the sources of `haylen-shaderc` itself. No time of a file decides anything, so a file that is saved without a change, a comment or another folder compiles nothing again, and a compiler built from other sources never reads the entries of this one. The command `haylen-shaderc --version` shows that digest, so two machines that share a folder and find nothing in it compare that line first.
- An entry holds its inputs whole and the command compares them, so two stages never take the result of each other. A damaged file is made again.
- The package is the same with the cache and without it: every code, the reflection, the programs and their hashes. Without `--source-map` it is the same byte for byte. With `--source-map`, two compilations differ in two places even without a cache. DXC writes some debug records of a DXIL container in an order that varies, while the program and its hash stay the same. The toolchain of Xcode records the names of its temporary files in each Metal library, while the Metal code that it compiles stays the same.
- A stage is found by its code after the preprocessor, without the lines and the files that hold it, so a line that a change adds or moves compiles only the stages whose code it changes. With `--source-map` the command writes the lines into the translations after it takes them from the folder, and only the DXIL containers and the Metal libraries, which hold the lines inside, compile again for every stage whose code moved.
- Any number of commands share a folder at once, such as the builds of several projects. The folder may be deleted at any time.
- The option `--cache-size` takes the size in GiB that the folder keeps, a whole number that is 5 without it. A command that finds more there as it ends removes the entries that no command used for the longest time, until four fifths of that size are left. An entry that a command used within the last day always stays, so two builds at the same time never remove the stages of each other. When those entries alone take more than the size, the folder grows past it, and the command prints one line with the room that it takes and this option. A command that finds the whole package in the folder uses the stages of the package too, so they stay as long as the package. Commands that share a folder take one size, since the smallest one decides what stays of the days before. A source with tens of thousands of variants needs a larger one, or its next change after a day compiles stages again that did not have to go.
- The shader tool of a port runs every time, since the command does not know what its results depend on.

## The bytecode of HLSL

A device of Direct3D 11 compiles the HLSL of a program with the shader compiler that Windows ships, `d3dcompiler_47.dll`, when it makes the program, which takes seconds for most stages of a large shader and more than a minute for a few. The option `--hlsl-bytecode` runs the same compiler ahead of time. It reads a package that was compiled before, makes the bytecode of shader model 5.0 of every source of the target `hlsl5` at the highest optimization and writes the package with the bytecode next to the HLSL:

```bash
haylen-shaderc rock.shader --output rock.shader --hlsl-bytecode --cache build/shader-stages
```

The step stands apart from the compilation of a source because it takes far longer than the rest and only a package that ships to Windows needs it, so a tool first leaves out the variants that an app never draws and then makes the bytecode of the ones it kept. Everything else of the package stays the same byte for byte, a package without HLSL stays as it is, and the stages compile in parallel on every processor of the machine. The shader compiler belongs to Windows, so the option fails on every other system with a sentence that says so.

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

- Storage buffers that a vertex or a fragment stage writes, the length of the array of a storage buffer, members that are structures and descriptor sets on storage buffers, push constants, storage images outside compute stages, `readonly` storage images, storage images without a format and the atomic functions of storage images.
- Combined samplers such as `sampler2D` in a declaration, since textures and samplers are separate objects that the stage combines where it samples.
- Arrays of textures, samplers, storage images or tile inputs, arrays of multisampled textures, 1D textures and storage images of other types than `image2D`, `image2DArray` and `image3D`.
- Descriptor sets, since bindings alone place every resource.
- Input and output blocks.
- Uniform block members of other types than the ones above, such as `mat3`, `uint` or structures.

## The command line

```text
haylen-shaderc <input.glsl> --output <file.shader> [--cache <dir>] [--cache-size <GiB>] [--fast-compression] [--include <dir>]... [--target <name>]... [--metal-library <target>=<sdk>,<triple>]... [--port-from <target>] [--port-command <argument>]... [--source-map] [--without <feature>]...
haylen-shaderc <input.shader> --output <file.shader> --hlsl-bytecode [--cache <dir>] [--cache-size <GiB>] [--fast-compression]
```

| Option | Meaning |
| --- | --- |
| `--output <file>` | The package to write. |
| `--cache <dir>` | A folder that keeps each stage as it compiles, so the next compilations compile only the stages that a change reaches, as the section on the stage cache describes. |
| `--cache-size <GiB>` | The size that the folder of `--cache` keeps, 5 without it. What was used within the last day stays in any case. |
| `--fast-compression` | Writes the package in less time and about a sixth larger, for a build of every day that does not ship. Without it, the command takes the time to write the smallest package. |
| `--include <dir>` | A folder where `@include` looks for files after the folder of the file that includes them. Repeat it for more folders. |
| `--target <name>` | Compiles for this target only. Repeat it for more targets. Without it, every target compiles. |
| `--hlsl-bytecode` | Reads a package that was compiled before instead of a source and stores the bytecode of every source of `hlsl5` next to it, as the section on the bytecode of HLSL describes. It runs only on Windows, and the options that say how a source compiles have no place beside it. |
| `--metal-library <target>=<sdk>,<triple>` | Compiles every source of a Metal target into a Metal library with the toolchain of Xcode, which `xcrun -sdk <sdk> metal -target <triple>` runs with every warning an error, such as `msl-macos=macosx,air64-apple-macos12.0`, `msl-ios=xros,air64-apple-xros1.0` for visionOS or `msl-ios-simulator=xrsimulator,air64-apple-xros1.0-simulator` for its simulator, and stores it next to the source in the package. Repeat it for more Metal targets. It needs the Metal toolchain of Xcode, which runs only on macOS. |
| `--port-command <argument>` | An argument of the shader tool of a port of Haylen. The compiler runs the tool once for every distinct code of the target that `--port-from` names, with the file of the code and the file to write after the arguments, and gives every program the target `port` with the code the tool wrote and the stages and bindings of the target it read. Repeat it for every argument of the tool. |
| `--port-from <target>` | The target whose code the shader tool of the port reads, `spirv` when it is not given. |
| `--source-map` | Writes the file and the line of the source of every statement into the code of the SPIR-V, Metal and HLSL targets and into the Metal libraries, as the section on source maps describes. |
| `--without <feature>` | Leaves out every variant that takes the feature. A feature that the source does not declare leaves out nothing. Repeat it for more features. A feature left out twice, or features that leave out every variant of the source, are wrong arguments. |
| `--help` | Shows the usage. |
| `--version` | Shows the version and, on a line of its own, the digest of the sources that the compiler was built from. Compilers of one digest share the entries of `--cache`, on every system. |

The command compiles the variants and the targets in parallel and writes the package to a temporary file next to the output, which then replaces the output at once, so a reader never sees half a package. The same source and the same options always give the same bytes on one system. Between systems only the DXIL of some stages may differ, by an order inside DXC. The command exits with 0 when it writes the package, with 1 when the source does not compile or the package cannot be written, and with 2 when the arguments are wrong.
