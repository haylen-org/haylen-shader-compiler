// The colors that a 3D view writes with the faults of a broken signal: bands of lines that slip sideways, blocks that show another part of the image and colors that split.
@include haylen/3d/post3d.glsl

@fs glitch3d_fs
@include_block haylen_post3d_fragment

// The strength, the seed, which changes at the rate of the effect, the height of a band in points and the farthest that a band slips as a share of the width of the image.
layout(binding=2) uniform glitch3d_params {
    vec4 fault;
};

float glitch3d_noise(vec2 cell) {
    vec3 seeded = fract(vec3(cell.xyx) * 0.1031 + fault.y * 0.6180339);
    seeded += dot(seeded, seeded.yzx + 33.33);
    return fract((seeded.x + seeded.y) * seeded.z);
}

vec4 haylen_post(HaylenPost p) {
    vec2 pixel = haylen_post_image_pixel(p.pixel);
    float height = max(fault.z * haylen_post_points(), 1.0);
    float band = floor(pixel.y / height);
    float slips = step(1.0 - fault.x * 0.35, glitch3d_noise(vec2(band, 3.0)));
    float move = slips * (glitch3d_noise(vec2(band, 7.0)) - 0.5) * 2.0;

    // A block spans a few bands and a part of the width, and shows the image from beside it.
    vec2 block = floor(pixel / vec2(height * 9.0, height * 3.0));
    float breaks = step(1.0 - fault.x * 0.08, glitch3d_noise(block + 31.0));
    move += breaks * (glitch3d_noise(block + 57.0) - 0.5) * 2.0;

    float x = p.uv.x + move * fault.w;
    float split = (0.15 + abs(move)) * fault.x * fault.w * 0.4;
    vec2 last = vec2(1.0) - haylen_post_size.zw * 0.5;
    vec4 center = haylen_post_read(min(vec2(fract(x), p.uv.y), last));
    float red = haylen_post_read(min(vec2(fract(x + split), p.uv.y), last)).r;
    float blue = haylen_post_read(min(vec2(fract(x - split), p.uv.y), last)).b;
    return vec4(min(red, center.a), center.g, min(blue, center.a), center.a);
}

@include_block haylen_post3d_main
@end

@program glitch3d haylen_post3d_vs glitch3d_fs
