// The fast approximate antialiasing of 3D views, which smooths the edges that one frame shows. The program `fxaa3d` finds the edge through each pixel by the contrast of the brightness around it, follows the edge both ways until it ends, and reads the light across the edge by how far the pixel lies from the nearer end, so a stair of pixels becomes a slope, and blends a pixel that differs from all its neighbors toward them. It measures the brightness of light compressed as x / (1 + x) under a curve close to that of sRGB, as the eye sees it, so bright light does not hide the edges of dim light. Every lookup stays inside its image. Its variant `additive` finds the edges of the light in the same way and reads the added light of a view whose camera clears only its depth across them, so that light takes the same smoothing as the light of the view. Its variant `stereo` smooths both eyes of a view of two eyes at once, in the layer of each eye.
@include haylen/3d/stereo3d.glsl

@feature additive HAYLEN_ADDITIVE
@variants * [additive] [stereo]

@fs fxaa3d_fs
// The settings: the contrast, as a share of the brightest light around the pixel, under which a pixel holds no edge, the contrast under which dim pixels hold none, how much a pixel that differs from all its neighbors blends toward them, and 1 for a view whose light is already compressed, as in a view of 8 bits. The size: the size of the view in pixels and 1 over it.
layout(binding=0) uniform fxaa3d_params {
    vec4 settings;
    vec4 size;
};

@include_block haylen_stereo3d

layout(binding=0) uniform haylen_layer_texture light_image;
layout(binding=0) uniform sampler light_sampler;
#ifdef HAYLEN_ADDITIVE
layout(binding=1) uniform haylen_layer_texture additive_image;
layout(binding=1) uniform sampler additive_sampler;
#endif

out vec4 frag_color;

const int kSteps = 12;

vec4 read_light(vec2 uv) {
    return textureLod(haylen_layer_sampler(light_image, light_sampler), haylen_layer_point(uv), 0.0);
}

// The image that the program writes, the light of the view or, in the variant `additive`, its added light.
vec4 read_output(vec2 uv) {
#ifdef HAYLEN_ADDITIVE
    return textureLod(haylen_layer_sampler(additive_image, additive_sampler), haylen_layer_point(uv), 0.0);
#else
    return read_light(uv);
#endif
}

float brightness(vec4 light) {
    float luma = dot(light.rgb, vec3(0.299, 0.587, 0.114));
    if (settings.w < 0.5) {
        luma = luma / (1.0 + luma);
    }
    return sqrt(max(luma, 0.0));
}

float brightness_at(vec2 uv) {
    return brightness(read_light(uv));
}

// The share of a step that the search takes at each of its steps, longer as it goes farther.
float step_size(int step) {
    if (step < 5) {
        return 1.0;
    }
    if (step == 5) {
        return 1.5;
    }
    if (step < 10) {
        return 2.0;
    }
    return step == 10 ? 4.0 : 8.0;
}

void main() {
    vec2 uv = gl_FragCoord.xy * size.zw;
    vec4 center = read_light(uv);
    float middle = brightness(center);
    float north = brightness_at(uv + vec2(0.0, -size.w));
    float south = brightness_at(uv + vec2(0.0, size.w));
    float west = brightness_at(uv + vec2(-size.z, 0.0));
    float east = brightness_at(uv + vec2(size.z, 0.0));
    float lowest = min(middle, min(min(north, south), min(west, east)));
    float highest = max(middle, max(max(north, south), max(west, east)));
    float range = highest - lowest;
    if (range < max(settings.y, highest * settings.x)) {
        frag_color = read_output(uv);
        return;
    }

    float north_west = brightness_at(uv + vec2(-size.z, -size.w));
    float north_east = brightness_at(uv + vec2(size.z, -size.w));
    float south_west = brightness_at(uv + vec2(-size.z, size.w));
    float south_east = brightness_at(uv + vec2(size.z, size.w));

    // An edge runs along the axis whose crossings change the brightness least.
    float across_rows = abs(north_west + south_west - 2.0 * west) + 2.0 * abs(north + south - 2.0 * middle) + abs(north_east + south_east - 2.0 * east);
    float across_columns = abs(north_west + north_east - 2.0 * north) + 2.0 * abs(west + east - 2.0 * middle) + abs(south_west + south_east - 2.0 * south);
    bool horizontal = across_columns >= across_rows;

    // The pixel steps toward the side of the edge with the larger change, half a pixel to the edge itself.
    float before = horizontal ? north : west;
    float after = horizontal ? south : east;
    float gradient_before = abs(before - middle);
    float gradient_after = abs(after - middle);
    float step_length = horizontal ? size.w : size.z;
    bool toward_before = gradient_before >= gradient_after;
    float edge_brightness = 0.5 * (middle + (toward_before ? before : after));
    float gradient = 0.25 * max(gradient_before, gradient_after);
    if (toward_before) {
        step_length = -step_length;
    }

    vec2 edge = uv;
    if (horizontal) {
        edge.y += step_length * 0.5;
    } else {
        edge.x += step_length * 0.5;
    }

    // The search follows the edge both ways until the brightness along it leaves the brightness of the edge.
    vec2 along = horizontal ? vec2(size.z, 0.0) : vec2(0.0, size.w);
    vec2 back = edge - along;
    vec2 forward = edge + along;
    float end_back = brightness_at(back) - edge_brightness;
    float end_forward = brightness_at(forward) - edge_brightness;
    bool done_back = abs(end_back) >= gradient;
    bool done_forward = abs(end_forward) >= gradient;
    for (int step = 1; step < kSteps; ++step) {
        if (done_back && done_forward) {
            break;
        }
        if (!done_back) {
            back -= along * step_size(step);
            end_back = brightness_at(back) - edge_brightness;
            done_back = abs(end_back) >= gradient;
        }
        if (!done_forward) {
            forward += along * step_size(step);
            end_forward = brightness_at(forward) - edge_brightness;
            done_forward = abs(end_forward) >= gradient;
        }
    }

    float distance_back = horizontal ? uv.x - back.x : uv.y - back.y;
    float distance_forward = horizontal ? forward.x - uv.x : forward.y - uv.y;
    bool nearer_back = distance_back < distance_forward;
    float nearest = min(distance_back, distance_forward);
    float length_of_edge = distance_back + distance_forward;

    // The pixel reads across the edge only where the nearer end turns the way that its own brightness lies from the edge.
    bool darker = middle - edge_brightness < 0.0;
    bool turns = ((nearer_back ? end_back : end_forward) < 0.0) != darker;
    float offset = turns ? 0.5 - nearest / length_of_edge : 0.0;

    // A pixel that differs from the average of its neighbors blends toward them, more the more it differs.
    float average = (2.0 * (north + south + west + east) + north_west + north_east + south_west + south_east) / 12.0;
    float lone = clamp(abs(average - middle) / range, 0.0, 1.0);
    float smooth_lone = (-2.0 * lone + 3.0) * lone * lone;
    offset = max(offset, smooth_lone * smooth_lone * settings.z);

    vec2 shifted = uv;
    if (horizontal) {
        shifted.y += offset * step_length;
    } else {
        shifted.x += offset * step_length;
    }
    frag_color = read_output(shifted);
}
@end

@program fxaa3d stereo3d_vs fxaa3d_fs
