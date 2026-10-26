// The colors that a 3D view writes as a screen of characters, each cell a character as dense as its part of the image is bright.
@include haylen/3d/post3d.glsl

@fs ascii3d_fs
@include_block haylen_post3d_fragment

// The height of a cell in points, 1 where each character takes the color of its cell, the count of the glyphs of the texture of the material, 0 for the glyphs of the engine, and the share of the effect, then the ink and the paper.
layout(binding=2) uniform ascii3d_params {
    vec4 cells;
    vec4 ink_color;
    vec4 paper_color;
};

// A strip of glyphs side by side from the darkest to the brightest, whose red channel holds the ink.
layout(binding=5) uniform texture2D glyphs;
layout(binding=5) uniform sampler glyphs_sampler;

// The characters of the engine from the darkest to the brightest, a space and " . : - + = % # * @ ", each of 5 by 5 dots in 25 bits, the first dot of the first row in the highest one.
const int ascii3d_glyphs[10] = int[10](0, 4, 131200, 14336, 145536, 459200, 27070835, 11512810, 22511061, 15589071);

float ascii3d_ink(vec2 within, int glyph) {
    // The dots leave a border around the character, so the characters stand apart.
    vec2 dots = (within * vec2(6.0, 8.0) - vec2(0.5, 1.5));
    ivec2 dot_place = ivec2(floor(dots));
    if (any(lessThan(dot_place, ivec2(0))) || any(greaterThan(dot_place, ivec2(4)))) {
        return 0.0;
    }
    return float((ascii3d_glyphs[glyph] >> (24 - dot_place.y * 5 - dot_place.x)) & 1);
}

vec4 haylen_post(HaylenPost p) {
    vec2 side = max(vec2(0.75, 1.0) * cells.x * haylen_post_points(), vec2(6.0, 8.0));
    vec2 cell = haylen_post_image_pixel(p.pixel) / side;
    vec2 center = ((floor(cell) + 0.5) * side - haylen_post_image_place.xy) * haylen_post_size.zw;
    vec2 quarter = side * haylen_post_size.zw * 0.25;
    vec4 color = vec4(0.0);
    for (int index = 0; index < 4; ++index) {
        vec2 corner = vec2(float(index & 1), float(index >> 1)) * 2.0 - 1.0;
        color += haylen_post_read(clamp(center + corner * quarter, vec2(0.0), vec2(1.0))) * 0.25;
    }

    float brightness = clamp(dot(color.rgb, vec3(0.299, 0.587, 0.114)), 0.0, 1.0);
    float ink = 0.0;
    if (cells.z > 0.5) {
        float glyph = min(floor(brightness * cells.z), cells.z - 1.0);
        ink = textureLod(sampler2D(glyphs, glyphs_sampler), vec2((glyph + fract(cell.x)) / cells.z, fract(cell.y)), 0.0).r;
    } else {
        ink = ascii3d_ink(fract(cell), int(min(brightness * 10.0, 9.0)));
    }

    float brightest = max(color.r, max(color.g, color.b));
    vec3 written = cells.y > 0.5 ? color.rgb / max(brightest, 0.001) * ink_color.rgb : ink_color.rgb;
    return mix(p.color, vec4(mix(paper_color.rgb, written, ink), 1.0), cells.w);
}

@include_block haylen_post3d_main
@end

@program ascii3d haylen_post3d_vs ascii3d_fs
