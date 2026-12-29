// Blurs an image over a radius that changes from pixel to pixel, from the sharp image and the atlas of its smaller blurred sizes. The program `progressive_mapped` reads the position of each pixel from an image, and `progressive` computes it along a line or out from a center.
@feature mapped HAYLEN_BLUR_MAPPED
@include haylen/screen.glsl

@fs progressive_fs
layout(binding=0) uniform progressive_fs_params {
    // The rows that take a point of the image to its share of the area of the map, with the size of the area in pixels in w.
    vec4 across;
    vec4 down;
    // The numbers that take a share of the area to the position of a linear map, or the center of a radial one and the inverse of its reach.
    vec4 shape;
    // Settings: x is 1 for a radial map, y the count of the stops, z the count of the sizes in the atlas, and w is 1 for a blur that reads nothing past its edges and 2 for one that also leaves what lies past them sharp.
    vec4 settings;
    // The rows that take a point of the image to its share of the box that a bounded blur keeps to, with the size of the box in pixels in w.
    vec4 box_across;
    vec4 box_down;
    // Base: x is the variance in pixels of the blur that every pixel takes besides the map.
    vec4 base;
    // Each step holds the offset of a stop in x and the deviation of its blur in pixels in y, and the variance in pixels of the size of the atlas with its index in z.
    vec4 steps[8];
    // The corner of each size in the atlas in xy and its extent in zw, as shares of the atlas.
    vec4 slots[8];
};
layout(binding=0) uniform texture2D sharp_texture;
layout(binding=1) uniform texture2D atlas_texture;
#ifdef HAYLEN_BLUR_MAPPED
layout(binding=2) uniform texture2D map_texture;
#endif
layout(binding=0) uniform sampler blur_sampler;

in vec2 uv;
out vec4 frag_color;

// The position of a pixel along the map from its share of the area.
float map_position(vec2 share) {
#ifdef HAYLEN_BLUR_MAPPED
    return textureLod(sampler2D(map_texture, blur_sampler), share, 0.0).r;
#else
    if (settings.x > 0.5) {
        return length((share - shape.xy) * shape.zw);
    }
    return dot(shape.xyz, vec3(share, 1.0));
#endif
}

// Each stop eases the deviation of the stops before it toward its own.
float deviation_at(float position) {
    float deviation = steps[0].y;
    int count = int(settings.y + 0.5);
    for (int index = 1; index < count; ++index) {
        float before = steps[index - 1].x;
        float share = clamp((position - before) / max(steps[index].x - before, 0.000001), 0.0, 1.0);
        deviation = mix(deviation, steps[index].y, share * share * (3.0 - 2.0 * share));
    }
    return deviation;
}

// Reads one size of the atlas through a cubic B-spline, whose sixteen weights four bilinear reads hold, so the texels of a small size never show as squares. The reads stay within the texels of the size, which its neighbours in the atlas touch.
vec4 read_size(int index) {
    vec4 slot = slots[index];
    vec2 atlas_size = vec2(textureSize(sampler2D(atlas_texture, blur_sampler), 0));
    vec2 size = slot.zw * atlas_size;
    vec2 point = uv * size - 0.5;
    vec2 cell = floor(point);
    vec2 part = point - cell;
    vec2 rest = 1.0 - part;
    vec2 first = rest * rest * rest / 6.0;
    vec2 last = part * part * part / 6.0;
    vec2 second = (4.0 - 6.0 * part * part + 3.0 * part * part * part) / 6.0;
    vec2 low_weight = first + second;
    vec2 high_weight = 1.0 - low_weight;
    vec2 low = clamp(cell - 0.5 + second / low_weight, vec2(0.5), size - 0.5);
    vec2 high = clamp(cell + 1.5 + last / high_weight, vec2(0.5), size - 0.5);
    low = slot.xy + low / atlas_size;
    high = slot.xy + high / atlas_size;
    vec4 above = textureLod(sampler2D(atlas_texture, blur_sampler), low, 0.0) * low_weight.x + textureLod(sampler2D(atlas_texture, blur_sampler), vec2(high.x, low.y), 0.0) * high_weight.x;
    vec4 below = textureLod(sampler2D(atlas_texture, blur_sampler), vec2(low.x, high.y), 0.0) * low_weight.x + textureLod(sampler2D(atlas_texture, blur_sampler), high, 0.0) * high_weight.x;
    return above * low_weight.y + below * high_weight.y;
}

// The share of a Gaussian that lies below a number of its deviations, as a logistic curve.
float gaussian_below(float deviations) {
    float at = clamp(deviations, -6.0, 6.0);
    return 1.0 / (1.0 + exp(-1.5976 * at - 0.07056 * at * at * at));
}

// How much of a Gaussian of the deviation around a point of the box lies inside the box.
float weight_inside(vec2 share, vec2 size, float deviation) {
    vec2 before = share * size / deviation;
    vec2 after = (1.0 - share) * size / deviation;
    return (gaussian_below(after.x) - gaussian_below(-before.x)) * (gaussian_below(after.y) - gaussian_below(-before.y));
}

// Two neighbouring sizes hold the blurs just below and just above the variance of the pixel, where the sharp image is the size below the first, and mixing them by their variances gives the blur its own variance. A bounded blur divides what the sizes hold, which is transparent past the box, by the share of the blur inside the box.
void main() {
    vec3 at = vec3(uv, 1.0);
    vec2 share = vec2(dot(across.xyz, at), dot(down.xyz, at));
    float deviation = deviation_at(map_position(share));
    float variance = base.x + deviation * deviation;

    int count = int(settings.z + 0.5);
    int upper = 0;
    for (int index = 0; index < count; ++index) {
        if (variance >= steps[index].z) {
            upper = index + 1;
        }
    }

    bool sharp = upper == 0;
    vec4 crisp = textureLod(sampler2D(sharp_texture, blur_sampler), uv, 0.0);
    vec4 color = sharp ? crisp : read_size(upper - 1);
    float low = sharp ? 0.0 : steps[upper - 1].z;
    float high = low;
    float mixed = 0.0;
    if (upper < count && variance > low) {
        high = steps[upper].z;
        mixed = (variance - low) / (high - low);
        color = mix(color, read_size(upper), mixed);
    }

    if (settings.w > 0.5) {
        vec2 place = vec2(dot(box_across.xyz, at), dot(box_down.xyz, at));
        vec2 size = vec2(box_across.w, box_down.w);
        float inside = sharp ? 1.0 : weight_inside(place, size, sqrt(low));
        inside = mixed > 0.0 ? mix(inside, weight_inside(place, size, sqrt(high)), mixed) : inside;
        color /= max(inside, 0.02);
        color /= max(color.a, 1.0);
        if (settings.w > 1.5) {
            vec2 cover = clamp(min(place, 1.0 - place) * size + 0.5, 0.0, 1.0);
            color = mix(crisp, color, cover.x * cover.y);
        }
    }
    frag_color = color;
}
@end

@program progressive screen_vs progressive_fs
@variants progressive [mapped]
