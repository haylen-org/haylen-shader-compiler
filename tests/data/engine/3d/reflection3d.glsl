// The reflections and the indirect light of the screen of 3D views, which read the thin G-buffer of a view and the light it drew in the frame before. At half the size of the view, the program `reflection3d` marches a ray from each surface along its reflection, spread by its roughness, through the depth that the view sees, and takes the light of the frame before where the ray meets a surface that faces it, `reflection3d_indirect`, compiled with `HAYLEN_INDIRECT`, marches a ray spread over the hemisphere above each surface by the cosine and takes the light that the surface it meets sends back, and `reflection3d_upsample`, compiled with `HAYLEN_UPSAMPLE`, brings the result to the size of the view across surfaces of one depth only. Each image keeps in its alpha the share that its light replaces of the light of the sky, and its light premultiplied by that share. Every program also compiles with `stereo` for a view of two eyes, which draws both eyes at once into the layers of its images, each eye through its own numbers, turn and matrix of the frame before, and the rays of each eye stay inside the layer of their eye. Every lookup stays inside its image.
@feature indirect HAYLEN_INDIRECT
@feature upsample HAYLEN_UPSAMPLE
@include haylen/3d/stereo3d.glsl
@include haylen/3d/view3d.glsl

@fs reflection3d_fs
@include_block haylen_stereo3d

// The numbers of the view that place its pixels in the space of its camera, the rows of the turn of the world into the space of the camera, the rows of the matrix that takes a point of the space of the camera to the clip space of the frame before, the settings: the farthest a ray travels and the thickness that a surface takes behind what the view sees, in meters, the roughness past which a surface reflects only the sky, and the depth that the depth image holds where no surface drew, the size of the image of half the size, and the frame that turns the rays with the offset of the pixels of the image of half the size from their place in the whole image that the view draws a part of and the most pixels of the view that a ray travels, 0 for no bound. A view of two eyes holds the numbers, the rows of the turn and the rows of the matrix of the frame before of each eye in arrays of two, which the names of one view read for the eye of the pixel.
layout(binding=0) uniform haylen_reflection3d_params {
#ifdef HAYLEN_STEREO
    vec4 eye_size[2];
    vec4 eye_projection[2];
    vec4 eye_offsets[2];
    vec4 eye_depth[2];
    vec4 eye_x[2];
    vec4 eye_y[2];
    vec4 eye_z[2];
    vec4 eye_reproject_x[2];
    vec4 eye_reproject_y[2];
    vec4 eye_reproject_z[2];
    vec4 eye_reproject_w[2];
#else
    vec4 view_size;
    vec4 view_projection;
    vec4 view_offsets;
    vec4 view_depth;
    vec4 view_x;
    vec4 view_y;
    vec4 view_z;
    vec4 reproject_x;
    vec4 reproject_y;
    vec4 reproject_z;
    vec4 reproject_w;
#endif
    vec4 settings;
    vec4 half_size;
    vec4 noise;
};

#ifdef HAYLEN_STEREO
#define view_size eye_size[haylen_eye]
#define view_projection eye_projection[haylen_eye]
#define view_offsets eye_offsets[haylen_eye]
#define view_depth eye_depth[haylen_eye]
#define view_x eye_x[haylen_eye]
#define view_y eye_y[haylen_eye]
#define view_z eye_z[haylen_eye]
#define reproject_x eye_reproject_x[haylen_eye]
#define reproject_y eye_reproject_y[haylen_eye]
#define reproject_z eye_reproject_z[haylen_eye]
#define reproject_w eye_reproject_w[haylen_eye]
#endif

@sample_type depth_image depth
@sampler_type depth_sampler nonfiltering
layout(binding=0) uniform haylen_layer_texture depth_image;
layout(binding=0) uniform sampler depth_sampler;
#ifdef HAYLEN_UPSAMPLE
@sampler_type half_sampler nonfiltering
layout(binding=2) uniform haylen_layer_texture half_light;
layout(binding=2) uniform sampler half_sampler;
#else
@sampler_type normals_sampler nonfiltering
layout(binding=1) uniform haylen_layer_texture normals_image;
layout(binding=1) uniform sampler normals_sampler;
layout(binding=3) uniform haylen_layer_texture previous_light;
layout(binding=3) uniform sampler previous_sampler;
#endif

out vec4 frag_color;

@include_block haylen_view3d

const float kPi = 3.14159265;

float read_depth(ivec2 texel) {
    return texelFetch(haylen_layer_sampler(depth_image, depth_sampler), haylen_layer_texel(clamp(texel, ivec2(0), ivec2(view_size.xy) - 1)), 0).r;
}

// The texel of the depth image that a texel of half the size reads: the first of the four it covers.
ivec2 source_texel(ivec2 half_texel) {
    return min(half_texel * 2, ivec2(view_size.xy) - 1);
}

#ifdef HAYLEN_UPSAMPLE
// Each pixel takes the 16 pixels of half the size around it, weighted by how near they lie and by how near their depth lies to its own, so the light of one surface never bleeds onto another.
void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    float depth = read_depth(pixel);
    if (depth == settings.w) {
        frag_color = vec4(0.0);
        return;
    }

    float distance = haylen_view_distance(depth, view_size, view_offsets, view_depth);
    vec2 center = gl_FragCoord.xy * 0.5 - 0.5;
    ivec2 base = ivec2(floor(center)) - 1;
    ivec2 last = ivec2(half_size.xy) - 1;
    vec4 sum = vec4(0.0);
    float weights = 0.0;
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            ivec2 tap = clamp(base + ivec2(x, y), ivec2(0), last);
            float tap_depth = read_depth(source_texel(tap));
            if (tap_depth != settings.w) {
                float tap_distance = haylen_view_distance(tap_depth, view_size, view_offsets, view_depth);
                vec2 offset = vec2(tap) - center;
                float weight = exp(-0.5 * dot(offset, offset)) * exp(-abs(tap_distance - distance) / (0.05 * distance)) + 1e-5;
                sum += texelFetch(haylen_layer_sampler(half_light, half_sampler), haylen_layer_texel(tap), 0) * weight;
                weights += weight;
            }
        }
    }

    frag_color = weights > 0.0 ? sum / weights : vec4(0.0);
}
#else
// The steps of a ray and the halvings that find where it meets a surface between two steps.
const int kSteps = 32;
const int kHalvings = 4;

float pixel_noise(vec2 pixel, float frame) {
    vec2 moved = pixel + frame * vec2(5.588238, 5.588238);
    return fract(52.9829189 * fract(dot(moved, vec2(0.06711056, 0.00583715))));
}

// Turns a direction of the frame of the normal into the space of the camera.
vec3 around_normal(vec3 n, vec3 local) {
    vec3 helper = abs(n.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
    vec3 t = normalize(cross(helper, n));
    vec3 b = cross(n, t);
    return t * local.x + b * local.y + n * local.z;
}

// How far a point lies behind what the view sees at its pixel, in meters, or a negative distance where it lies in front, and a large one where the view sees no surface or the point leaves the view.
float behind_surface(vec3 point, out vec2 landing) {
    landing = haylen_view_pixel(point, view_size, view_projection, view_offsets);
    if (view_offsets.z * point.z + view_offsets.w <= 0.0 || any(lessThan(landing, vec2(0.0))) || any(greaterThanEqual(landing, view_size.xy))) {
        return 1e30;
    }

    float seen = read_depth(ivec2(landing));
    if (seen == settings.w) {
        return -1e30;
    }
    return -point.z - haylen_view_distance(seen, view_size, view_offsets, view_depth);
}

// The light of the frame before at the point where a ray meets a surface, fading near the edges of the view and toward the end of the ray, so a reflection never ends at a hard line, or nothing where the ray meets the back of the surface or the point lies outside the frame before.
vec4 light_at(vec3 origin, vec3 direction, float far, vec2 landing) {
    ivec2 hit = clamp(ivec2(landing), ivec2(0), ivec2(view_size.xy) - 1);
    vec3 hit_world = haylen_unfold_normal(texelFetch(haylen_layer_sampler(normals_image, normals_sampler), haylen_layer_texel(hit), 0).rg);
    vec3 hit_normal = vec3(dot(view_x.xyz, hit_world), dot(view_y.xyz, hit_world), dot(view_z.xyz, hit_world));
    if (dot(hit_normal, direction) > 0.0) {
        return vec4(0.0);
    }

    vec3 point = origin + direction * far;
    vec4 clip = reproject_x * point.x + reproject_y * point.y + reproject_z * point.z + reproject_w;
    if (clip.w <= 0.0) {
        return vec4(0.0);
    }
    vec2 device = clip.xy / clip.w;
    vec2 place = vec2(device.x, -device.y) * 0.5 + 0.5;
    if (any(lessThan(place, vec2(0.0))) || any(greaterThan(place, vec2(1.0)))) {
        return vec4(0.0);
    }

    vec2 edges = min(place, 1.0 - place);
    float fade = clamp(min(edges.x, edges.y) * 10.0, 0.0, 1.0) * clamp((1.0 - far / settings.x) * 4.0, 0.0, 1.0);
    vec2 kept = clamp(place * view_size.xy, vec2(0.5), view_size.xy - 0.5) / view_size.xy;
    return vec4(textureLod(haylen_layer_sampler(previous_light, previous_sampler), haylen_layer_point(kept), 0.0).rgb, 1.0) * fade;
}

// Marches the ray in steps of one size on the screen, from the surface to where it reaches its length, comes close to the camera or leaves the view, passing behind surfaces deeper than the thickness, and returns the light of the frame before at the surface it meets in its color with 1 in its alpha, or 0 where it leaves the view, meets the back of a surface or reaches its end. The depth of each step follows the perspective, through the w of clip space, which is linear in the space of the camera and whose reciprocal is linear on the screen. Where the ray meets a surface, it halves its last step to find the place.
vec4 trace(vec3 origin, vec3 direction, float start) {
    float reach = settings.x;
    float w_start = view_offsets.z * origin.z + view_offsets.w;
    float w_slope = view_offsets.z * direction.z;
    if (w_slope < 0.0) {
        reach = min(reach, 0.9 * w_start / -w_slope);
    }

    vec2 first = haylen_view_pixel(origin, view_size, view_projection, view_offsets);
    vec2 delta = haylen_view_pixel(origin + direction * reach, view_size, view_projection, view_offsets) - first;
    float inside = 1.0;
    if (noise.w > 0.0) {
        inside = min(inside, noise.w / max(length(delta), 1e-4));
    }
    for (int axis = 0; axis < 2; ++axis) {
        if (first[axis] + delta[axis] < 0.0) {
            inside = min(inside, -first[axis] / delta[axis]);
        }
        if (first[axis] + delta[axis] > view_size[axis]) {
            inside = min(inside, (view_size[axis] - first[axis]) / delta[axis]);
        }
    }

    // The march ends through its condition once a step leaves the view or meets a surface, between the last step in front of a surface and the step that meets it.
    float w_end = w_start + w_slope * reach;
    float near = 0.0;
    float far = 0.0;
    vec2 landing = vec2(0.0);
    bool marching = true;
    bool met = false;
    for (int index = 0; index < kSteps && marching; ++index) {
        float share = inside * (float(index) + start) / float(kSteps);
        float w = 1.0 / mix(1.0 / w_start, 1.0 / w_end, share);
        float travel = abs(w_slope) > 1e-6 ? (w - w_start) / w_slope : reach * share;
        vec2 step_landing;
        vec3 step_point = origin + direction * travel;
        float behind = behind_surface(step_point, step_landing);
        met = behind > 0.001 * -step_point.z && behind <= settings.y;
        if (met) {
            far = travel;
            landing = step_landing;
        } else {
            near = travel;
        }
        marching = behind <= 1e29 && !met;
    }
    if (!met) {
        return vec4(0.0);
    }

    for (int halving = 0; halving < kHalvings; ++halving) {
        float middle = 0.5 * (near + far);
        vec2 middle_landing;
        vec3 middle_point = origin + direction * middle;
        if (behind_surface(middle_point, middle_landing) > 0.001 * -middle_point.z) {
            far = middle;
            landing = middle_landing;
        } else {
            near = middle;
        }
    }
    return light_at(origin, direction, far, landing);
}

void main() {
    ivec2 texel = source_texel(ivec2(gl_FragCoord.xy));
    float depth = read_depth(texel);
    if (depth == settings.w) {
        frag_color = vec4(0.0);
        return;
    }

    vec3 p = haylen_view_position(vec2(texel) + 0.5, depth, view_size, view_projection, view_offsets, view_depth);
    vec4 surface = texelFetch(haylen_layer_sampler(normals_image, normals_sampler), haylen_layer_texel(texel), 0);
    vec3 world_normal = haylen_unfold_normal(surface.rg);
    vec3 n = normalize(vec3(dot(view_x.xyz, world_normal), dot(view_y.xyz, world_normal), dot(view_z.xyz, world_normal)));
    vec3 v = normalize(-p);
    if (dot(n, v) < 0.0) {
        n = -n;
    }

    vec2 place = gl_FragCoord.xy + noise.yz;
    vec2 random = vec2(pixel_noise(place, noise.x), pixel_noise(place.yx + 31.0, noise.x));
    float start = pixel_noise(place + 57.0, noise.x);
    vec3 origin = p + n * (0.002 * -p.z);
#ifdef HAYLEN_INDIRECT
    // A direction spread by the cosine over the hemisphere, whose light times pi is what the hemisphere gives the surface.
    float across = sqrt(random.x);
    float angle = 2.0 * kPi * random.y;
    vec3 direction = around_normal(n, vec3(cos(angle) * across, sin(angle) * across, sqrt(1.0 - random.x)));
    vec4 found = trace(origin, direction, start);
    frag_color = vec4(found.rgb * kPi, found.a);
#else
    float roughness = surface.b;
    if (roughness >= settings.z) {
        frag_color = vec4(0.0);
        return;
    }

    // A normal of the microfacets drawn from the distribution of GGX by the roughness, whose mirror spreads the reflection as the surface does.
    float alpha = max(roughness * roughness, 0.002);
    float alpha2 = alpha * alpha;
    float cosine = sqrt((1.0 - random.x) / (1.0 + (alpha2 - 1.0) * random.x));
    float sine = sqrt(1.0 - cosine * cosine);
    float angle = 2.0 * kPi * random.y;
    vec3 facet = around_normal(n, vec3(cos(angle) * sine, sin(angle) * sine, cosine));
    vec3 direction = reflect(-v, facet);
    if (dot(direction, n) <= 0.0) {
        direction = reflect(-v, n);
    }

    float fade = clamp((settings.z - roughness) / (0.2 * settings.z), 0.0, 1.0);
    frag_color = trace(origin, direction, start) * fade;
#endif
}
#endif
@end

@program reflection3d stereo3d_vs reflection3d_fs
@variants reflection3d [indirect|upsample] [stereo]
