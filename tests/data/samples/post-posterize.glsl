// A post material of the test project at the stage of the output, which test G3D-042 offers: it rounds each channel of the encoded colors of the image to `levels` steps, so the steps look even as people see them, with a noise of each pixel that `dither` scales and that hides the edges of the steps.
@include haylen/3d/post3d.glsl

@fs post_posterize_fs
@include_block haylen_post3d_fragment

layout(binding=2) uniform post_posterize_params {
    float levels;
    float dither;
};

vec4 haylen_post(HaylenPost p) {
    if (p.color.a <= 0.0) {
        return p.color;
    }

    vec3 color = p.color.rgb / p.color.a;
    float steps = max(levels - 1.0, 1.0);
    float noise = fract(52.9829189 * fract(dot(floor(p.pixel), vec2(0.06711056, 0.00583715))));
    vec3 stepped = floor(color * steps + 0.5 + dither * (noise - 0.5)) / steps;
    return vec4(clamp(stepped, 0.0, 1.0) * p.color.a, p.color.a);
}

@include_block haylen_post3d_main
@end

@program post_posterize haylen_post3d_vs post_posterize_fs
