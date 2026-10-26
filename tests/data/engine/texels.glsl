// Copies the pixels of one layer of one mip level of a texture of any kind into images of 8 bits that every GPU device reads back, one program for each kind of texture. The programs write formats of 8 bits as their bytes, and the variant `floats` writes the bits of the float of each channel into an image of its own, so every other format reaches the CPU as the GPU samples it.
@include haylen/screen.glsl
@feature floats HAYLEN_FLOATS
@variants * [floats]

@block texels_out
// The mip level, the layer, face or slice, the side of the faces of a cube in pixels, and 1 for colors that the sampler decoded from the curve of sRGB, which go back to it.
layout(binding=0) uniform texels_params {
    vec4 texels_place;
};

#ifdef HAYLEN_FLOATS
layout(location=0) out vec4 frag_red;
layout(location=1) out vec4 frag_green;
layout(location=2) out vec4 frag_blue;
layout(location=3) out vec4 frag_alpha;

// The four bytes of a float from its lowest one, as the channels of a pixel of 8 bits hold them.
vec4 texels_bytes(float value) {
    uint bits = floatBitsToUint(value);
    return vec4(uvec4(bits, bits >> 8, bits >> 16, bits >> 24) & 255u) / 255.0;
}

void texels_write(vec4 texel) {
    frag_red = texels_bytes(texel.r);
    frag_green = texels_bytes(texel.g);
    frag_blue = texels_bytes(texel.b);
    frag_alpha = texels_bytes(texel.a);
}
#else
layout(location=0) out vec4 frag_color;

void texels_write(vec4 texel) {
    if (texels_place.w > 0.5) {
        texel.rgb = mix(texel.rgb * 12.92, 1.055 * pow(max(texel.rgb, vec3(0.0031308)), vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), texel.rgb));
    }
    frag_color = texel;
}
#endif
@end

// The direction of the center of a pixel of a face of a cube, whose faces run in the order +X, -X, +Y, -Y, +Z and -Z with their rows from the top.
@block texels_direction
vec3 texels_direction(int face) {
    vec2 place = gl_FragCoord.xy / texels_place.z * 2.0 - 1.0;
    if (face == 0) {
        return vec3(1.0, -place.y, -place.x);
    }
    if (face == 1) {
        return vec3(-1.0, -place.y, place.x);
    }
    if (face == 2) {
        return vec3(place.x, 1.0, place.y);
    }
    if (face == 3) {
        return vec3(place.x, -1.0, -place.y);
    }
    if (face == 4) {
        return vec3(place.x, -place.y, 1.0);
    }
    return vec3(-place.x, -place.y, -1.0);
}
@end

@fs texels_flat_fs
@include_block texels_out
@sample_type texels_image unfilterable_float
@sampler_type texels_sampler nonfiltering
layout(binding=0) uniform texture2D texels_image;
layout(binding=0) uniform sampler texels_sampler;

void main() {
    texels_write(texelFetch(sampler2D(texels_image, texels_sampler), ivec2(gl_FragCoord.xy), int(texels_place.x)));
}
@end

@fs texels_array_fs
@include_block texels_out
@sample_type texels_image unfilterable_float
@sampler_type texels_sampler nonfiltering
layout(binding=0) uniform texture2DArray texels_image;
layout(binding=0) uniform sampler texels_sampler;

void main() {
    texels_write(texelFetch(sampler2DArray(texels_image, texels_sampler), ivec3(gl_FragCoord.xy, texels_place.y), int(texels_place.x)));
}
@end

@fs texels_volume_fs
@include_block texels_out
@sample_type texels_image unfilterable_float
@sampler_type texels_sampler nonfiltering
layout(binding=0) uniform texture3D texels_image;
layout(binding=0) uniform sampler texels_sampler;

void main() {
    texels_write(texelFetch(sampler3D(texels_image, texels_sampler), ivec3(gl_FragCoord.xy, texels_place.y), int(texels_place.x)));
}
@end

@fs texels_cube_fs
@include_block texels_out
@include_block texels_direction
@sample_type texels_image unfilterable_float
@sampler_type texels_sampler nonfiltering
layout(binding=0) uniform textureCube texels_image;
layout(binding=0) uniform sampler texels_sampler;

void main() {
    texels_write(textureLod(samplerCube(texels_image, texels_sampler), texels_direction(int(texels_place.y)), texels_place.x));
}
@end

@fs texels_cube_array_fs
@include_block texels_out
@include_block texels_direction
@sample_type texels_image unfilterable_float
@sampler_type texels_sampler nonfiltering
layout(binding=0) uniform textureCubeArray texels_image;
layout(binding=0) uniform sampler texels_sampler;

void main() {
    int layer = int(texels_place.y);
    texels_write(textureLod(samplerCubeArray(texels_image, texels_sampler), vec4(texels_direction(layer % 6), float(layer / 6)), texels_place.x));
}
@end

@program flat screen_vs texels_flat_fs
@program array screen_vs texels_array_fs
@program volume screen_vs texels_volume_fs
@program cube screen_vs texels_cube_fs
@program cubeArray screen_vs texels_cube_array_fs
