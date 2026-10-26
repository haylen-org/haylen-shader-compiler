// Draws the color image of a 3D view into its area of the destination of the frame, taking its linear light through the tone mapping of its camera into the sRGB that the destinations of the frame hold. The renderer compiles it with `HAYLEN_AGX`, `HAYLEN_ACES` or `HAYLEN_NEUTRAL` for the curve of the camera, and without them for a view that clips its light at 1.
@include ../screen.glsl

@fs output3d_fs
// The settings: 1 in the first number when the rows of the image run from the bottom, as on OpenGL, the lines that the view covers in the second, 0 for all of them, 1 for columns and 2 for rows, and the parity of those lines in the third. The area is the rectangle that the view covers, in pixels of the destination from its top-left corner.
layout(binding=0) uniform output3d_params {
    vec4 settings;
    vec4 area;
};
layout(binding=0) uniform texture2D view_texture;
layout(binding=0) uniform sampler view_sampler;

in vec2 uv;
out vec4 frag_color;

// Only values past the linear segment take the curve, which are positive, so the power takes a base that cannot be negative.
vec3 encode_srgb(vec3 linear) {
    vec3 low = linear * 12.92;
    vec3 high = 1.055 * pow(max(linear, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055;
    return mix(high, low, vec3(lessThanEqual(linear, vec3(0.0031308))));
}

#ifdef HAYLEN_AGX
// The polynomial that follows the sigmoid of AgX over its range of exposure.
vec3 agx_contrast(vec3 x) {
    vec3 x2 = x * x;
    vec3 x4 = x2 * x2;
    return 15.5 * x4 * x2 - 40.14 * x4 * x + 31.96 * x4 - 6.868 * x2 * x + 0.4298 * x2 + 0.1191 * x - 0.00232;
}

// AgX works in the primaries of Rec. 2020: it insets them toward white, takes the light as stops from 12.47 below middle gray to 4.03 above it through its sigmoid, outsets the primaries and returns to the primaries of sRGB, so bright light rolls off toward white without a hard edge or a shift of hue.
vec3 tone_map(vec3 light) {
    const mat3 to_rec2020 = mat3(vec3(0.6274, 0.0691, 0.0164), vec3(0.3293, 0.9195, 0.0880), vec3(0.0433, 0.0113, 0.8956));
    const mat3 inset = mat3(vec3(0.856627153315983, 0.137318972929847, 0.11189821299995), vec3(0.0951212405381588, 0.761241990602591, 0.0767994186031903), vec3(0.0482516061458583, 0.101439036467562, 0.811302368396859));
    const mat3 outset = mat3(vec3(1.1271005818144368, -0.1413297634984383, -0.14132976349843826), vec3(-0.11060664309660323, 1.157823702216272, -0.11060664309660294), vec3(-0.016493938717834573, -0.016493938717834257, 1.2519364065950405));
    const mat3 to_srgb = mat3(vec3(1.6605, -0.1246, -0.0182), vec3(-0.5876, 1.1329, -0.1006), vec3(-0.0728, -0.0083, 1.1187));
    const float min_stops = -12.47393;
    const float max_stops = 4.026069;

    vec3 color = inset * (to_rec2020 * light);
    color = clamp((log2(max(color, vec3(1e-10))) - min_stops) / (max_stops - min_stops), 0.0, 1.0);
    color = outset * agx_contrast(color);
    color = pow(max(color, vec3(0.0)), vec3(2.2));
    return clamp(to_srgb * color, 0.0, 1.0);
}
#endif

#ifdef HAYLEN_ACES
// The fit of the reference rendering and output transforms of ACES for a display of sRGB: the light goes into the working primaries of ACES, through the curve of the transforms and back.
vec3 tone_map(vec3 light) {
    const mat3 to_aces = mat3(vec3(0.59719, 0.07600, 0.02840), vec3(0.35458, 0.90834, 0.13383), vec3(0.04823, 0.01566, 0.83777));
    const mat3 to_srgb = mat3(vec3(1.60475, -0.10208, -0.00327), vec3(-0.53108, 1.10813, -0.07276), vec3(-0.07367, -0.00605, 1.07602));

    vec3 color = to_aces * light;
    vec3 numerator = color * (color + 0.0245786) - 0.000090537;
    vec3 denominator = color * (0.983729 * color + 0.4329510) + 0.238081;
    return clamp(to_srgb * (numerator / denominator), 0.0, 1.0);
}
#endif

#ifdef HAYLEN_NEUTRAL
// The neutral curve keeps light below 0.76 as it is, apart from a small offset of the darkest channel, and compresses the light above it toward white, desaturating what it compresses, so base colors under a light of 1 keep their colors.
vec3 tone_map(vec3 light) {
    const float compression_start = 0.76;
    const float desaturation = 0.15;

    float lowest = min(light.r, min(light.g, light.b));
    float offset = lowest < 0.08 ? lowest - 6.25 * lowest * lowest : 0.04;
    vec3 color = light - offset;
    float peak = max(color.r, max(color.g, color.b));
    if (peak < compression_start) {
        return color;
    }

    float headroom = 1.0 - compression_start;
    float new_peak = 1.0 - headroom * headroom / (peak + headroom - compression_start);
    color *= new_peak / peak;
    float toward_white = 1.0 - 1.0 / (desaturation * (peak - new_peak) + 1.0);
    return mix(color, vec3(new_peak), toward_white);
}
#endif

// The image holds light premultiplied by its alpha, which takes its curve and its encoding without its alpha and is premultiplied again. An eye of a stereo view that covers alternate columns or rows of the display leaves the lines of the other eye, which the coordinates of the area give in the turn of the display.
void main() {
    if (settings.y > 0.5) {
        vec2 pixel = floor(area.xy + uv * area.zw);
        float line = settings.y > 1.5 ? pixel.y : pixel.x;
        if (mod(line, 2.0) != settings.z) {
            discard;
        }
    }

    vec2 point = settings.x > 0.5 ? vec2(uv.x, 1.0 - uv.y) : uv;
    vec4 light = texture(sampler2D(view_texture, view_sampler), point);
    vec3 straight = light.a > 0.0 ? max(light.rgb / light.a, vec3(0.0)) : vec3(0.0);
#if defined(HAYLEN_AGX) || defined(HAYLEN_ACES) || defined(HAYLEN_NEUTRAL)
    straight = tone_map(straight);
#else
    straight = min(straight, vec3(1.0));
#endif
    frag_color = vec4(encode_srgb(straight) * light.a, light.a);
}
@end

@program output3d screen_vs output3d_fs
