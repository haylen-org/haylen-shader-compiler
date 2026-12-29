// Compute stages that write storage images of every format, and read and write those of one channel of 32 bits.
@cs floats_cs
layout(local_size_x = 8, local_size_y = 8) in;
layout(binding=0) uniform texture2D source_texture;
layout(binding=0) uniform sampler source_sampler;
layout(binding=0, rgba32f) uniform writeonly image2D whole_image;
layout(binding=1, rgba16f) uniform writeonly image2DArray half_image;
layout(binding=2, rgba8) uniform writeonly image3D byte_image;
layout(binding=3, rgba8_snorm) uniform writeonly image2D signed_image;
layout(binding=4, r32f) uniform image2D sum_image;

void main() {
    ivec2 pixel = ivec2(gl_GlobalInvocationID.xy);
    vec4 color = textureLod(sampler2D(source_texture, source_sampler), vec2(pixel) / vec2(imageSize(whole_image)), 0.0);
    imageStore(whole_image, pixel, color);
    imageStore(half_image, ivec3(pixel, 1), color);
    imageStore(byte_image, ivec3(pixel, 2), color);
    imageStore(signed_image, pixel, color * 2.0 - 1.0);
    imageStore(sum_image, pixel, imageLoad(sum_image, pixel) + color.x);
}
@end

@cs integers_cs
layout(local_size_x = 4, local_size_y = 4, local_size_z = 2) in;
layout(binding=0, rgba32ui) uniform writeonly uimage2D words_image;
layout(binding=1, rgba16ui) uniform writeonly uimage2D shorts_image;
layout(binding=2, rgba8ui) uniform writeonly uimage2D bytes_image;
layout(binding=3, r32ui) uniform uimage2D hits_image;
layout(binding=4, rgba32i) uniform writeonly iimage2D signed_words_image;
layout(binding=5, rgba16i) uniform writeonly iimage2D signed_shorts_image;
layout(binding=6, rgba8i) uniform writeonly iimage2D signed_bytes_image;
layout(binding=7, r32i) uniform iimage3D levels_image;

void main() {
    uvec3 place = gl_GlobalInvocationID;
    ivec2 pixel = ivec2(place.xy);
    imageStore(words_image, pixel, place.xyzz);
    imageStore(shorts_image, pixel, place.xyzz & 0xffffu);
    imageStore(bytes_image, pixel, place.xyzz & 0xffu);
    imageStore(hits_image, pixel, imageLoad(hits_image, pixel) + 1u);
    imageStore(signed_words_image, pixel, -ivec4(place.xyzz));
    imageStore(signed_shorts_image, pixel, ivec4(place.xyzz));
    imageStore(signed_bytes_image, pixel, ivec4(place.xyzz) - 64);
    imageStore(levels_image, ivec3(place), imageLoad(levels_image, ivec3(place)) - 1);
}
@end

@program images_floats floats_cs
@program images_integers integers_cs
