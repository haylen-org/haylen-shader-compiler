// The colors that a 3D view writes, rounded to a few steps of each channel, with a pattern that spreads the rounding over neighboring cells as old screens and printers did.
@include haylen/3d/post3d.glsl

@fs posterize3d_fs
@include_block haylen_post3d_fragment

// The steps of each channel, the pattern, 0 for none, 1 for the ordered cells of a Bayer matrix and 2 for noise, the side of a cell of the pattern in points and the share of the effect.
layout(binding=2) uniform posterize3d_params {
    vec4 steps;
};

// The threshold of a cell of the Bayer matrix of 8 by 8 cells, from 0 to 1, which three levels of the matrix of 2 by 2 cells make.
float posterize3d_bayer(ivec2 cell) {
    int value = 0;
    for (int level = 0; level < 3; ++level) {
        int x = (cell.x >> level) & 1;
        int y = (cell.y >> level) & 1;
        value = value * 4 + ((x ^ y) * 2 + y);
    }
    return (float(value) + 0.5) / 64.0;
}

float posterize3d_noise(vec2 cell) {
    vec3 seeded = fract(vec3(cell.xyx) * 0.1031);
    seeded += dot(seeded, seeded.yzx + 33.33);
    return fract((seeded.x + seeded.y) * seeded.z);
}

vec4 haylen_post(HaylenPost p) {
    vec3 color = p.color.a > 0.0 ? p.color.rgb / p.color.a : vec3(0.0);
    vec2 cell = floor(haylen_post_image_pixel(p.pixel) / max(floor(steps.z * haylen_post_points() + 0.5), 1.0));
    float threshold = steps.y < 0.5 ? 0.5 : steps.y < 1.5 ? posterize3d_bayer(ivec2(cell)) : posterize3d_noise(cell);
    float last = steps.x - 1.0;
    vec3 rounded = clamp(floor(color * last + threshold) / last, 0.0, 1.0);
    return vec4(mix(color, rounded, steps.w) * p.color.a, p.color.a);
}

@include_block haylen_post3d_main
@end

@program posterize3d haylen_post3d_vs posterize3d_fs
