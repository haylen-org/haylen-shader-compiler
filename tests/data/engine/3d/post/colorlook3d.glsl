// The colors that a 3D view writes in the look of an old or treated film, and a color that covers them.
@include haylen/3d/post3d.glsl

@fs colorlook3d_fs
@include_block haylen_post3d_fragment

// The look, 0 for none, 1 for sepia, 2 for a film without its bleach, 3 for one color and 4 for a film of two strips, with its share, then the color of the look of one color, and the color that covers the image by its alpha.
layout(binding=2) uniform colorlook3d_params {
    vec4 look;
    vec4 tone;
    vec4 cover;
};

vec3 colorlook3d_apply(vec3 color) {
    float gray = dot(color, vec3(0.299, 0.587, 0.114));
    if (look.x < 0.5) {
        return color;
    }
    if (look.x < 1.5) {
        return vec3(dot(color, vec3(0.393, 0.769, 0.189)), dot(color, vec3(0.349, 0.686, 0.168)), dot(color, vec3(0.272, 0.534, 0.131)));
    }
    if (look.x < 2.5) {
        // The silver that the bleach would take stays over the colors as a gray image, which hardens the contrast and pales the colors.
        vec3 dark = 2.0 * color * gray;
        vec3 bright = 1.0 - 2.0 * (1.0 - color) * (1.0 - gray);
        return mix(dark, bright, smoothstep(0.45, 0.55, gray));
    }
    if (look.x < 3.5) {
        return tone.rgb * gray;
    }
    // One strip holds the red and the other the green with the blue, which come back as an orange red and a blue green.
    float warm = color.r;
    float cool = mix(color.g, color.b, 0.45);
    return vec3(mix(cool, warm, 0.95), mix(cool, warm, 0.18), mix(cool, warm, 0.06));
}

vec4 haylen_post(HaylenPost p) {
    vec3 color = p.color.a > 0.0 ? p.color.rgb / p.color.a : vec3(0.0);
    vec3 treated = mix(color, max(colorlook3d_apply(color), vec3(0.0)), look.y) * p.color.a;
    return vec4(mix(treated, cover.rgb, cover.a), mix(p.color.a, 1.0, cover.a));
}

@include_block haylen_post3d_main
@end

@program colorlook3d haylen_post3d_vs colorlook3d_fs
