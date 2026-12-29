// A post material of the test project at the stage of the lens in three passes, which test G3D-045 offers. The pass with the feature `bright` keeps the light above `threshold` on an image of a quarter of the size, the pass with the feature `blur` spreads it over the pixels around each one on that image, and the last pass adds the spread light, times `strength`, to the image of the view.
@include haylen/3d/post3d.glsl

@feature bright POST_GLOW_BRIGHT
@feature blur POST_GLOW_BLUR
@variants post_glow [bright] [blur] [stereo]

@fs post_glow_fs
@include_block haylen_post3d_fragment

layout(binding=2) uniform post_glow_params {
    float threshold;
    float strength;
};

vec4 haylen_post(HaylenPost p) {
#if defined(POST_GLOW_BRIGHT)
    return vec4(max(p.color.rgb - vec3(threshold), vec3(0.0)), 0.0);
#elif defined(POST_GLOW_BLUR)
    vec2 texel = 1.0 / p.size;
    vec3 sum = vec3(0.0);
    float weights = 0.0;
    for (int x = -3; x <= 3; x++) {
        for (int y = -3; y <= 3; y++) {
            float weight = exp(-float(x * x + y * y) / 6.0);
            sum += haylen_post_read(p.uv + vec2(float(x), float(y)) * texel).rgb * weight;
            weights += weight;
        }
    }
    return vec4(sum / weights, 0.0);
#else
    vec4 view = haylen_post_read_light(p.uv);
    return vec4(view.rgb + p.color.rgb * strength, view.a);
#endif
}

@include_block haylen_post3d_main
@end

@program post_glow haylen_post3d_vs post_glow_fs
