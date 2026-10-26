// The bloom of 3D views, the glow that bright light spreads around itself as it scatters in a lens and in the eye. The program `bloom3d` shrinks an image to half its size with thirteen lookups that overlap, which keep the shape of small lights without flicker, and `bloom3d_first`, compiled with `HAYLEN_FIRST`, takes the light of the view there, past a soft threshold, and weighs each group of lookups by the inverse of its brightness, so a single very bright pixel does not shimmer as it moves. The program `bloom3d_up`, compiled with `HAYLEN_UP`, spreads an image over the one twice its size with a tent of nine lookups, which the blend of its pipeline adds to what that image holds, and `bloom3d_combine`, compiled with `HAYLEN_COMBINE`, adds the glow to the light of the view, times its intensity, and the glow seen through the dirt of a lens. Every program takes `stereo` for a view of two eyes, whose images are arrays of two layers that each pass draws at once, while the dirt of the lens is one image for both eyes.
@feature first HAYLEN_FIRST
@feature up HAYLEN_UP
@feature combine HAYLEN_COMBINE
@include haylen/3d/stereo3d.glsl
@include haylen/3d/tone3d.glsl

@fs bloom3d_fs
// The settings: the threshold of the light that glows and the share of the threshold over which the glow fades in, 1 for a view whose light is compressed, as in a view of 8 bits, and the spread of the tent in pixels of its source. The size: 1 over the size of the source image and 1 over the size of the image that the pass draws into. The glow: its intensity and the intensity of the dirt of the lens.
layout(binding=0) uniform bloom3d_params {
    vec4 settings;
    vec4 size;
    vec4 glow;
};

@include_block haylen_stereo3d

layout(binding=0) uniform haylen_layer_texture source_image;
layout(binding=0) uniform sampler source_sampler;
#ifdef HAYLEN_COMBINE
layout(binding=1) uniform haylen_layer_texture glow_image;
layout(binding=1) uniform sampler glow_sampler;
layout(binding=2) uniform texture2D dirt_image;
layout(binding=2) uniform sampler dirt_sampler;
#endif

out vec4 frag_color;

@include_block haylen_tone3d

vec3 read(vec2 place) {
    return textureLod(haylen_layer_sampler(source_image, source_sampler), haylen_layer_point(place), 0.0).rgb;
}

#if defined(HAYLEN_FIRST)
vec3 read_light(vec2 place) {
    vec3 light = read(place);
    return settings.z > 0.5 ? haylen_expand_light(light) : light;
}

float weigh(vec3 a, vec3 b, vec3 c, vec3 d) {
    vec3 sum = (a + b + c + d) * 0.25;
    return 1.0 / (1.0 + max(sum.r, max(sum.g, sum.b)));
}
#endif

void main() {
    // The places follow the pixels of the images as they lie in memory, which is the same for the source and the image it draws into.
    vec2 uv = gl_FragCoord.xy * size.zw;
#if defined(HAYLEN_COMBINE)
    vec4 light = textureLod(haylen_layer_sampler(source_image, source_sampler), haylen_layer_point(uv), 0.0);
    vec3 spread = textureLod(haylen_layer_sampler(glow_image, glow_sampler), haylen_layer_point(uv), 0.0).rgb;
    vec3 dirt = textureLod(sampler2D(dirt_image, dirt_sampler), uv, 0.0).rgb;
    vec3 color = settings.z > 0.5 ? haylen_expand_light(light.rgb) : light.rgb;
    color += spread * (glow.x + dirt * glow.y);
    if (settings.z > 0.5) {
        color = color / (1.0 + color);
    }
    frag_color = vec4(color, light.a);
#elif defined(HAYLEN_UP)
    vec2 step = size.xy * settings.w;
    vec3 sum = read(uv) * 4.0;
    sum += (read(uv + vec2(-step.x, 0.0)) + read(uv + vec2(step.x, 0.0)) + read(uv + vec2(0.0, -step.y)) + read(uv + vec2(0.0, step.y))) * 2.0;
    sum += read(uv - step) + read(uv + step) + read(uv + vec2(-step.x, step.y)) + read(uv + vec2(step.x, -step.y));
    frag_color = vec4(sum / 16.0, 1.0);
#else
    // Thirteen lookups between the pixels of the source: a group of four around the middle and four groups of four at the corners, which overlap at their edges.
    vec2 texel = size.xy;
#if defined(HAYLEN_FIRST)
    vec3 a = read_light(uv + texel * vec2(-2.0, -2.0));
    vec3 b = read_light(uv + texel * vec2(0.0, -2.0));
    vec3 c = read_light(uv + texel * vec2(2.0, -2.0));
    vec3 d = read_light(uv + texel * vec2(-1.0, -1.0));
    vec3 e = read_light(uv + texel * vec2(1.0, -1.0));
    vec3 f = read_light(uv + texel * vec2(-2.0, 0.0));
    vec3 g = read_light(uv);
    vec3 h = read_light(uv + texel * vec2(2.0, 0.0));
    vec3 i = read_light(uv + texel * vec2(-1.0, 1.0));
    vec3 j = read_light(uv + texel * vec2(1.0, 1.0));
    vec3 k = read_light(uv + texel * vec2(-2.0, 2.0));
    vec3 l = read_light(uv + texel * vec2(0.0, 2.0));
    vec3 m = read_light(uv + texel * vec2(2.0, 2.0));
    float center = weigh(d, e, i, j);
    float top_left = weigh(a, b, f, g);
    float top_right = weigh(b, c, g, h);
    float bottom_left = weigh(f, g, k, l);
    float bottom_right = weigh(g, h, l, m);
    vec3 sum = (d + e + i + j) * 0.25 * center * 0.5;
    sum += (a + b + f + g) * 0.25 * top_left * 0.125;
    sum += (b + c + g + h) * 0.25 * top_right * 0.125;
    sum += (f + g + k + l) * 0.25 * bottom_left * 0.125;
    sum += (g + h + l + m) * 0.25 * bottom_right * 0.125;
    vec3 color = sum / (center * 0.5 + (top_left + top_right + bottom_left + bottom_right) * 0.125);

    // The soft threshold keeps the light above the threshold and fades in the light just under it, over the share of the threshold of its knee.
    float brightest = max(color.r, max(color.g, color.b));
    float knee = settings.x * settings.y + 1e-5;
    float soft = clamp(brightest - settings.x + knee, 0.0, 2.0 * knee);
    soft = soft * soft / (4.0 * knee);
    float kept = max(soft, brightest - settings.x) / max(brightest, 1e-5);
    frag_color = vec4(color * kept, 1.0);
#else
    vec3 sum = (read(uv + texel * vec2(-1.0, -1.0)) + read(uv + texel * vec2(1.0, -1.0)) + read(uv + texel * vec2(-1.0, 1.0)) + read(uv + texel * vec2(1.0, 1.0))) * 0.125;
    sum += (read(uv + texel * vec2(-2.0, -2.0)) + read(uv + texel * vec2(2.0, -2.0)) + read(uv + texel * vec2(-2.0, 2.0)) + read(uv + texel * vec2(2.0, 2.0))) * 0.03125;
    sum += (read(uv + texel * vec2(0.0, -2.0)) + read(uv + texel * vec2(-2.0, 0.0)) + read(uv + texel * vec2(2.0, 0.0)) + read(uv + texel * vec2(0.0, 2.0))) * 0.0625;
    sum += read(uv) * 0.125;
    frag_color = vec4(sum, 1.0);
#endif
#endif
}
@end

@program bloom3d stereo3d_vs bloom3d_fs
@variants bloom3d [first|up|combine] [stereo]
