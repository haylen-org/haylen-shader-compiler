// The post material of the retro screen at the stage of the display: it moves the red and the blue of the image apart by `bleed` pixels, darkens it in `lines` soft horizontal lines by `strength` and darkens its corners, as the screen of an old television does.
@include haylen/3d/post3d.glsl

@fs retro_screen_fs
@include_block haylen_post3d_fragment

layout(binding=2) uniform retro_screen_params {
    float strength;
    float lines;
    float bleed;
};

vec4 haylen_post(HaylenPost p) {
    vec2 shift = vec2(bleed / p.size.x, 0.0);
    float red = haylen_post_read(p.uv - shift).r;
    float blue = haylen_post_read(p.uv + shift).b;
    float wave = 0.5 + 0.5 * cos(6.2831853 * p.uv.y * lines);
    vec2 centered = p.uv * 2.0 - 1.0;
    float corners = 1.0 - 0.35 * strength * dot(centered, centered);
    return vec4(vec3(red, p.color.g, blue) * (1.0 - strength * wave) * corners, p.color.a);
}

@include_block haylen_post3d_main
@end

@program retro_screen haylen_post3d_vs retro_screen_fs
