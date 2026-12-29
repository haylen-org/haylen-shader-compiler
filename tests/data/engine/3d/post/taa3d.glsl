// The temporal antialiasing of 3D views, which gathers the samples that the jitter of a view spreads over the frames into each pixel. The program `taa3d` follows the motion of the nearest surface around each pixel to where it lay in the frame before, reads the history there between its pixels through a cubic filter that keeps it sharp, clips the history to the spread of the light around the pixel, so light that changed or uncovered takes its new value at once, and blends it with the light of the frame. It works on light compressed by its brightest channel, so a bright sample on an edge weighs no more than a dim one, in the luminance and chroma of YCoCg, whose box fits the colors of a neighborhood closely. Every lookup stays inside its image. Its variant `stereo` gathers both eyes of a view of two eyes at once, each in its own layer of the images.
@include haylen/3d/stereo3d.glsl
@include haylen/3d/tone3d.glsl

@fs taa3d_fs
@include_block haylen_stereo3d
// The settings: the share of the history that a pixel keeps, how many spreads of the light around the pixel the history may stray from their mean, 1 when the view holds its frame before, and 1 when the depth runs reversed, with the nearest depth the largest. The size: the size of the view in pixels, 1 for a view whose light is already compressed, as in a view of 8 bits, and 1 while the view holds still, so the history holds what the frame shows at the same pixel.
layout(binding=0) uniform taa3d_params {
    vec4 settings;
    vec4 size;
};

@sampler_type light_sampler nonfiltering
layout(binding=0) uniform haylen_layer_texture light_image;
layout(binding=0) uniform sampler light_sampler;
layout(binding=1) uniform haylen_layer_texture history_image;
layout(binding=1) uniform sampler history_sampler;
@sampler_type motion_sampler nonfiltering
layout(binding=2) uniform haylen_layer_texture motion_image;
layout(binding=2) uniform sampler motion_sampler;
@sample_type depth_image depth
@sampler_type depth_sampler nonfiltering
layout(binding=3) uniform haylen_layer_texture depth_image;
layout(binding=3) uniform sampler depth_sampler;

out vec4 frag_color;

@include_block haylen_expand3d

ivec2 inside(ivec2 texel) {
    return clamp(texel, ivec2(0), ivec2(size.xy) - 1);
}

// The light of a view of floats goes through x / (1 + m), where m is its brightest channel, which the way back undoes exactly, and then into YCoCg with the alpha kept.
vec4 to_working(vec4 light) {
    vec3 color = light.rgb;
    if (size.z < 0.5) {
        color = color / (1.0 + max(color.r, max(color.g, color.b)));
    }
    return vec4(dot(color, vec3(0.25, 0.5, 0.25)), dot(color, vec3(0.5, 0.0, -0.5)), dot(color, vec3(-0.25, 0.5, -0.25)), light.a);
}

vec4 from_working(vec4 working) {
    vec3 color = vec3(working.x + working.y - working.z, working.x + working.z, working.x - working.y - working.z);
    if (size.z < 0.5) {
        color = color / max(1.0 - max(color.r, max(color.g, color.b)), 1.0 / 256.0);
    }
    return vec4(max(color, vec3(0.0)), clamp(working.a, 0.0, 1.0));
}

vec4 read_working(ivec2 texel) {
    return to_working(texelFetch(haylen_layer_sampler(light_image, light_sampler), haylen_layer_texel(inside(texel)), 0));
}

// The history between its pixels through the cubic filter of Catmull and Rom, in five lookups of the linear filter, whose negative lobes keep edges sharp, kept from going below 0.
vec4 read_history(vec2 pixel) {
    vec2 center = floor(pixel - 0.5) + 0.5;
    vec2 f = pixel - center;
    vec2 f2 = f * f;
    vec2 f3 = f2 * f;
    vec2 w0 = -0.5 * f3 + f2 - 0.5 * f;
    vec2 w1 = 1.5 * f3 - 2.5 * f2 + 1.0;
    vec2 w2 = -1.5 * f3 + 2.0 * f2 + 0.5 * f;
    vec2 w3 = 0.5 * f3 - 0.5 * f2;
    vec2 w12 = w1 + w2;
    vec2 middle = clamp(center + w2 / w12, vec2(0.5), size.xy - 0.5) / size.xy;
    vec2 before = clamp(center - 1.0, vec2(0.5), size.xy - 0.5) / size.xy;
    vec2 after = clamp(center + 2.0, vec2(0.5), size.xy - 0.5) / size.xy;
    vec4 sum = textureLod(haylen_layer_sampler(history_image, history_sampler), haylen_layer_point(vec2(middle.x, before.y)), 0.0) * (w12.x * w0.y);
    sum += textureLod(haylen_layer_sampler(history_image, history_sampler), haylen_layer_point(vec2(before.x, middle.y)), 0.0) * (w0.x * w12.y);
    sum += textureLod(haylen_layer_sampler(history_image, history_sampler), haylen_layer_point(middle), 0.0) * (w12.x * w12.y);
    sum += textureLod(haylen_layer_sampler(history_image, history_sampler), haylen_layer_point(vec2(after.x, middle.y)), 0.0) * (w3.x * w12.y);
    sum += textureLod(haylen_layer_sampler(history_image, history_sampler), haylen_layer_point(vec2(middle.x, after.y)), 0.0) * (w12.x * w3.y);
    float weight = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
    return max(sum / weight, vec4(0.0));
}

// Moves the color of the history toward the middle of the box until it lies inside it, which keeps its hue better than clamping each channel, and clamps its alpha to the alpha around the pixel. The alpha stays out of the clip, since it is the same in every pixel of an opaque view, and a box that thin would turn the rounding of the filtered history into a clip that pulls the color toward the middle of its box.
vec4 clip_to_box(vec4 history, vec4 low, vec4 high) {
    vec3 middle = 0.5 * (low.xyz + high.xyz);
    vec3 half_size = 0.5 * (high.xyz - low.xyz) + 1e-5;
    vec3 offset = history.xyz - middle;
    vec3 units = abs(offset / half_size);
    float largest = max(units.x, max(units.y, units.z));
    vec3 color = largest > 1.0 ? middle + offset / largest : history.xyz;
    return vec4(color, clamp(history.w, low.w, high.w));
}

void main() {
    ivec2 texel = ivec2(gl_FragCoord.xy);
    vec4 current = read_working(texel);

    // The motion of the nearest surface of the three by three pixels around the pixel, so the edge of a surface that moves over another moves with it.
    ivec2 nearest = texel;
    float best = texelFetch(haylen_layer_sampler(depth_image, depth_sampler), haylen_layer_texel(texel), 0).r;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            ivec2 tap = inside(texel + ivec2(x, y));
            float depth = texelFetch(haylen_layer_sampler(depth_image, depth_sampler), haylen_layer_texel(tap), 0).r;
            bool nearer = settings.w > 0.5 ? depth > best : depth < best;
            if (nearer) {
                best = depth;
                nearest = tap;
            }
        }
    }
    vec2 motion = texelFetch(haylen_layer_sampler(motion_image, motion_sampler), haylen_layer_texel(nearest), 0).xy;
    vec2 previous = gl_FragCoord.xy - motion;
    if (settings.z < 0.5 || any(lessThan(previous, vec2(0.0))) || any(greaterThanEqual(previous, size.xy))) {
        frag_color = from_working(current);
        return;
    }

    // A view that holds still gathers the plain average of the light of its frames at each pixel, without a clip, since only the jitter and the noise of its effects changed what the pixel shows. The average runs on the light itself, expanded from a view of 8 bits, since an average of compressed light would weigh bright frames too little.
    if (size.w > 0.5) {
        vec4 light = texelFetch(haylen_layer_sampler(light_image, light_sampler), haylen_layer_texel(texel), 0);
        vec4 kept = texelFetch(haylen_layer_sampler(history_image, history_sampler), haylen_layer_texel(texel), 0);
        if (size.z > 0.5) {
            light.rgb = haylen_expand_light(light.rgb);
            kept.rgb = haylen_expand_light(kept.rgb);
        }

        vec4 gathered = mix(light, kept, settings.x);
        if (size.z > 0.5) {
            gathered.rgb = gathered.rgb / (1.0 + gathered.rgb);
        }

        frag_color = gathered;
        return;
    }

    // The box of the light around the pixel: its mean within the spreads that the settings allow, inside the least and the most it holds.
    vec4 mean = vec4(0.0);
    vec4 square = vec4(0.0);
    vec4 low = current;
    vec4 high = current;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec4 value = read_working(texel + ivec2(x, y));
            mean += value;
            square += value * value;
            low = min(low, value);
            high = max(high, value);
        }
    }
    mean /= 9.0;
    vec4 spread = sqrt(max(square / 9.0 - mean * mean, vec4(0.0))) * settings.y;
    vec4 history = to_working(read_history(previous));
    history = clip_to_box(history, max(low, mean - spread), min(high, mean + spread));
    frag_color = from_working(mix(current, history, settings.x));
}
@end

@program taa3d stereo3d_vs taa3d_fs
@variants taa3d [stereo]
