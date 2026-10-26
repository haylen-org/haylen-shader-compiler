// A post material of the test project at the stage of the display, which test G3D-042 offers: it darkens the image in soft horizontal lines, `lines` of them over the height of the view, by `strength`, and darkens its corners a little, as the screen of an old monitor does.
@include haylen/3d/post3d.glsl

@fs post_scanlines_fs
@include_block haylen_post3d_fragment

layout(binding=2) uniform post_scanlines_params {
    float strength;
    float lines;
};

vec4 haylen_post(HaylenPost p) {
    float wave = 0.5 + 0.5 * cos(6.2831853 * p.uv.y * lines);
    vec2 centered = p.uv * 2.0 - 1.0;
    float corners = 1.0 - 0.3 * strength * dot(centered, centered);
    return vec4(p.color.rgb * (1.0 - strength * wave) * corners, p.color.a);
}

@include_block haylen_post3d_main
@end

@program post_scanlines haylen_post3d_vs post_scanlines_fs
