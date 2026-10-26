// The ambient occlusion of 3D views, which reads the thin G-buffer of a view. The program `occlusion3d` measures at half the size of the view how much of the hemisphere above each surface the surfaces around it hide, and `occlusion3d_blur`, compiled with `HAYLEN_BLUR`, blurs that image at the size of the view across the surfaces of one depth only, so the occlusion of one surface never bleeds onto another. Every lookup stays inside its image.
@include ../screen.glsl
@include haylen/view3d.glsl

@fs occlusion3d_fs
// The numbers of the view that place its pixels in the space of its camera, the rows of the turn of the world into the space of the camera, and the settings: the radius in meters, the intensity, the bias as a share of the radius and the depth that the depth image holds where no surface drew, then the size of the image of half the size in pixels.
layout(binding=0) uniform occlusion3d_params {
    vec4 view_size;
    vec4 view_projection;
    vec4 view_offsets;
    vec4 view_depth;
    vec4 view_x;
    vec4 view_y;
    vec4 view_z;
    vec4 settings;
    vec4 half_size;
};

@sample_type depth_image depth
@sampler_type depth_sampler nonfiltering
layout(binding=0) uniform texture2D depth_image;
layout(binding=0) uniform sampler depth_sampler;
#ifdef HAYLEN_BLUR
@sampler_type half_sampler nonfiltering
layout(binding=2) uniform texture2D half_occlusion;
layout(binding=2) uniform sampler half_sampler;
#else
@sampler_type normals_sampler nonfiltering
layout(binding=1) uniform texture2D normals_image;
layout(binding=1) uniform sampler normals_sampler;
#endif

out vec4 frag_color;

@include_block haylen_view3d

// The samples that each pixel of half the size takes in the hemisphere above its surface.
const int kSamples = 12;

// The golden angle in radians, which spreads the samples around the normal evenly.
const float kGoldenAngle = 2.39996323;

float read_depth(ivec2 texel) {
    ivec2 last = ivec2(view_size.xy) - 1;
    return texelFetch(sampler2D(depth_image, depth_sampler), clamp(texel, ivec2(0), last), 0).r;
}

// The texel of the depth image that a pixel of half the size measures: the first of the four it covers.
ivec2 source_texel(ivec2 half_texel) {
    return min(half_texel * 2, ivec2(view_size.xy) - 1);
}

#ifdef HAYLEN_BLUR
// Each pixel takes the 16 pixels of half the size around it, weighted by how near they lie and by how near their depth lies to its own, so the blur stops at the edges of surfaces.
void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    float depth = read_depth(pixel);
    if (depth == settings.w) {
        frag_color = vec4(1.0);
        return;
    }

    float distance = haylen_view_distance(depth, view_size, view_offsets, view_depth);
    vec2 center = gl_FragCoord.xy * 0.5 - 0.5;
    ivec2 base = ivec2(floor(center)) - 1;
    ivec2 last = ivec2(half_size.xy) - 1;
    float sum = 0.0;
    float weights = 0.0;
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            ivec2 tap = clamp(base + ivec2(x, y), ivec2(0), last);
            float tap_depth = read_depth(source_texel(tap));
            if (tap_depth == settings.w) {
                continue;
            }

            float tap_distance = haylen_view_distance(tap_depth, view_size, view_offsets, view_depth);
            vec2 offset = vec2(tap) - center;
            float near = exp(-0.5 * dot(offset, offset));
            float same = exp(-abs(tap_distance - distance) / (0.05 * distance));
            float weight = near * same + 1e-5;
            sum += texelFetch(sampler2D(half_occlusion, half_sampler), tap, 0).r * weight;
            weights += weight;
        }
    }

    frag_color = vec4(weights > 0.0 ? sum / weights : 1.0);
}
#else
// The pixel measures how many points spread through the hemisphere above its surface lie behind the surfaces that the view sees in front of them, counting only the surfaces within the radius, and points that leave the view hide nothing.
void main() {
    ivec2 texel = source_texel(ivec2(gl_FragCoord.xy));
    float depth = read_depth(texel);
    if (depth == settings.w) {
        frag_color = vec4(1.0);
        return;
    }

    vec2 pixel = vec2(texel) + 0.5;
    vec3 p = haylen_view_position(pixel, depth, view_size, view_projection, view_offsets, view_depth);
    vec3 world_normal = haylen_unfold_normal(texelFetch(sampler2D(normals_image, normals_sampler), texel, 0).rg);
    vec3 n = normalize(vec3(dot(view_x.xyz, world_normal), dot(view_y.xyz, world_normal), dot(view_z.xyz, world_normal)));
    if (dot(n, p) > 0.0) {
        n = -n;
    }

    // The samples turn around the normal by one of 16 angles, laid out over each square of 4 by 4 pixels as an ordered dither, so the blur, which takes 4 by 4 pixels, gathers every angle and leaves no pattern.
    ivec2 cell = ivec2(gl_FragCoord.xy) & 3;
    int crossed = cell.x ^ cell.y;
    int order = ((crossed & 1) << 3) | ((cell.y & 1) << 2) | (crossed & 2) | ((cell.y & 2) >> 1);
    float turn = 6.28318531 * (float(order) + 0.5) / 16.0;
    vec3 helper = abs(n.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
    vec3 t = normalize(cross(helper, n));
    vec3 b = cross(n, t);
    float radius = settings.x;
    float bias = settings.z * radius;
    float occluded = 0.0;
    for (int index = 0; index < kSamples; ++index) {
        float share = (float(index) + 0.5) / float(kSamples);
        float across = sqrt(share);
        float angle = float(index) * kGoldenAngle + turn;
        vec3 direction = t * (cos(angle) * across) + b * (sin(angle) * across) + n * sqrt(1.0 - share);
        vec3 point = p + direction * (radius * mix(0.2, 1.0, share * share));
        if (view_offsets.z * point.z + view_offsets.w <= 0.0) {
            continue;
        }

        vec2 landing = haylen_view_pixel(point, view_size, view_projection, view_offsets);
        if (any(lessThan(landing, vec2(0.0))) || any(greaterThanEqual(landing, view_size.xy))) {
            continue;
        }

        float seen = read_depth(ivec2(landing));
        if (seen == settings.w) {
            continue;
        }

        float seen_distance = haylen_view_distance(seen, view_size, view_offsets, view_depth);
        float reach = smoothstep(0.0, 1.0, radius / max(abs(-p.z - seen_distance), 1e-4));
        occluded += seen_distance <= -point.z - bias ? reach : 0.0;
    }

    frag_color = vec4(clamp(1.0 - settings.y * occluded / float(kSamples), 0.0, 1.0));
}
#endif
@end

@program occlusion3d screen_vs occlusion3d_fs
