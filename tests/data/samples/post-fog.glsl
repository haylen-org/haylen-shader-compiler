// A post material of the test project at the stage of the display, which test G3D-045 offers: it reads the depth of the view and mixes `color` into each surface by its distance past `start` meters, thicker as `density` grows, and it whitens the tops of the surfaces that face up with a frost as strong as `frost`, from the normals of the view, while the backdrop keeps its colors.
@include haylen/3d/post3d.glsl

@fs post_fog_fs
@include_block haylen_post3d_fragment
@include_block haylen_post3d_depth
@include_block haylen_post3d_normals

layout(binding=2) uniform post_fog_params {
    vec4 color;
    float density;
    float start;
    float frost;
};

vec4 haylen_post(HaylenPost p) {
    if (!haylen_post_surface(p.uv)) {
        return p.color;
    }

    float up = smoothstep(0.6, 0.95, haylen_post_normal(p.uv).y);
    vec3 frosted = mix(p.color.rgb, vec3(0.92, 0.95, 1.0) * p.color.a, up * frost);
    float distance = max(haylen_post_distance(p.uv) - start, 0.0);
    float amount = 1.0 - exp(-density * distance);
    return vec4(mix(frosted, color.rgb * p.color.a, amount), p.color.a);
}

@include_block haylen_post3d_main
@end

@program post_fog haylen_post3d_vs post_fog_fs
