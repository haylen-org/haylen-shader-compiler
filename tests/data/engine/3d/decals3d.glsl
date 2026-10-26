// The program that copies a texture of a decal into a layer of the texture array that the decals of a frame read, `decals3d_copy`, which draws the texture over the whole layer. A texture larger than the layer blends every texel that a pixel of the layer covers, through its mip levels where it has them and through a grid of lookups where it has none.
@include haylen/screen.glsl
@include haylen/tone.glsl

@fs decals3d_copy_fs
// The mip level of the texture that a lookup reads, the lookups along each side of the grid, 1 over the side of the layer in pixels, and what the texture holds: 0 for values as they are, 1 for a base color, 2 for a base color that its sampler decodes, 3 for another color that its sampler decodes.
layout(binding=0) uniform decals3d_params {
    vec4 settings;
};

layout(binding=0) uniform texture2D source_image;
layout(binding=0) uniform sampler source_sampler;

in vec2 uv;
out vec4 frag_color;

@include_block haylen_encode

// A base color keeps its alpha in its channels, so the color of its clear texels, which most images leave black, never darkens the edge of a picture that shrinks. The layer holds every color encoded with the curve of sRGB, whose steps the eye sees least.
vec4 read_source(vec2 place) {
    vec4 value = textureLod(sampler2D(source_image, source_sampler), place, settings.x);
    if (settings.w > 1.5) {
        value.rgb = haylen_encode_srgb(value.rgb);
    }
    if (settings.w > 0.5 && settings.w < 2.5) {
        value.rgb *= value.a;
    }
    return value;
}

void main() {
    int lookups = int(settings.y + 0.5);
    vec4 sum = vec4(0.0);
    for (int row = 0; row < 16; ++row) {
        if (row >= lookups) {
            break;
        }

        for (int column = 0; column < 16; ++column) {
            if (column >= lookups) {
                break;
            }

            vec2 share = (vec2(column, row) + 0.5) / float(lookups) - 0.5;
            sum += read_source(uv + share * settings.z);
        }
    }

    frag_color = sum / float(lookups * lookups);
}
@end

@program decals3d_copy screen_vs decals3d_copy_fs
