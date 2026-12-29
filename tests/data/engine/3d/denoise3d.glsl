// The denoiser of the effects of 3D views, which takes the noise out of an image that an effect measured with few samples in each pixel, at the size of the view or a share of it. The program `denoise3d` blends each pixel with the history of the view where the motion of the view and the depth of the frame before show that the history holds the same surface, after it clips the history to the spread of the values around the pixel, and `denoise3d_spatial`, compiled with `HAYLEN_SPATIAL`, blurs the image over a widening step across surfaces of one depth and one facing only. The program `denoise3d_upsample`, compiled with `HAYLEN_UPSAMPLE`, brings an image smaller than the view to the size of the view without crossing the edges of its surfaces. Every program also compiles with `stereo` for a view of two eyes, which draws both eyes at once in the layers of its images, each eye through its own numbers. Every lookup stays inside its image.
@feature spatial HAYLEN_SPATIAL
@feature upsample HAYLEN_UPSAMPLE
@include haylen/3d/stereo3d.glsl
@include haylen/3d/view3d.glsl

@fs denoise3d_fs
@include_block haylen_stereo3d

// The numbers of the view that place its pixels, the depth numbers of the frame before in the same four rows, the settings: the share of the history that a pixel keeps, the depth that the depth image holds where no surface drew, 1 when the view holds its frame before, and the step of the blur in pixels, the size of the image and the pixels of the view across each of its pixels, and 1 when the blur narrows with the roughness of each surface, with 1 when the view holds still, so the history holds what the frame shows, and the value that the upsampling writes where no surface drew. A view of two eyes holds the numbers of each eye now and in the frame before in arrays of two, which the names of one view read for the eye of the pixel.
layout(binding=0) uniform haylen_denoise3d_params {
#ifdef HAYLEN_STEREO
    vec4 eye_size[2];
    vec4 eye_projection[2];
    vec4 eye_offsets[2];
    vec4 eye_depth[2];
    vec4 eye_previous_size[2];
    vec4 eye_previous_projection[2];
    vec4 eye_previous_offsets[2];
    vec4 eye_previous_depth[2];
#else
    vec4 view_size;
    vec4 view_projection;
    vec4 view_offsets;
    vec4 view_depth;
    vec4 previous_size;
    vec4 previous_projection;
    vec4 previous_offsets;
    vec4 previous_depth;
#endif
    vec4 settings;
    vec4 image_size;
    vec4 blur;
};

#ifdef HAYLEN_STEREO
#define view_size eye_size[haylen_eye]
#define view_projection eye_projection[haylen_eye]
#define view_offsets eye_offsets[haylen_eye]
#define view_depth eye_depth[haylen_eye]
#define previous_size eye_previous_size[haylen_eye]
#define previous_projection eye_previous_projection[haylen_eye]
#define previous_offsets eye_previous_offsets[haylen_eye]
#define previous_depth eye_previous_depth[haylen_eye]
#endif

@sampler_type noisy_sampler nonfiltering
layout(binding=0) uniform haylen_layer_texture noisy_image;
layout(binding=0) uniform sampler noisy_sampler;
@sample_type depth_image depth
@sampler_type depth_sampler nonfiltering
layout(binding=2) uniform haylen_layer_texture depth_image;
layout(binding=2) uniform sampler depth_sampler;
#ifdef HAYLEN_SPATIAL
@sampler_type normals_sampler nonfiltering
layout(binding=3) uniform haylen_layer_texture normals_image;
layout(binding=3) uniform sampler normals_sampler;
#elif !defined(HAYLEN_UPSAMPLE)
layout(binding=1) uniform haylen_layer_texture history_image;
layout(binding=1) uniform sampler history_sampler;
@sampler_type motion_sampler nonfiltering
layout(binding=3) uniform haylen_layer_texture motion_image;
layout(binding=3) uniform sampler motion_sampler;
@sample_type previous_depth_image depth
@sampler_type previous_depth_sampler nonfiltering
layout(binding=4) uniform haylen_layer_texture previous_depth_image;
layout(binding=4) uniform sampler previous_depth_sampler;
#endif

out vec4 frag_color;

@include_block haylen_view3d

vec4 read_noisy(ivec2 texel) {
    return texelFetch(haylen_layer_sampler(noisy_image, noisy_sampler), haylen_layer_texel(clamp(texel, ivec2(0), ivec2(image_size.xy) - 1)), 0);
}

// The texel of the view under the middle of a pixel of the image.
ivec2 view_texel(ivec2 texel) {
    return clamp(ivec2((vec2(texel) + 0.5) * image_size.zw), ivec2(0), ivec2(view_size.xy) - 1);
}

float read_depth(ivec2 texel) {
    return texelFetch(haylen_layer_sampler(depth_image, depth_sampler), haylen_layer_texel(clamp(texel, ivec2(0), ivec2(view_size.xy) - 1)), 0).r;
}

#ifdef HAYLEN_SPATIAL
// A blur of five by five taps of the cubic B-spline whose taps lie the step apart, which repeats with steps of 1, 2, 4 and 8 to cover a wide area with few taps. A tap weighs less the farther its surface lies from the surface of the pixel along the camera and the more it faces another way, and a blur that follows the roughness narrows to the pixel itself on a mirror, whose reflection stays sharp.
void main() {
    ivec2 texel = ivec2(gl_FragCoord.xy);
    ivec2 center = view_texel(texel);
    float depth = read_depth(center);
    vec4 own = read_noisy(texel);
    if (depth == settings.y) {
        frag_color = own;
        return;
    }

    float distance = haylen_view_distance(depth, view_size, view_offsets, view_depth);
    vec4 surface = texelFetch(haylen_layer_sampler(normals_image, normals_sampler), haylen_layer_texel(center), 0);
    vec3 normal = haylen_unfold_normal(surface.rg);
    int step = int(settings.w);
    float spread = blur.x > 0.5 ? max(surface.b * 16.0, 1e-3) : 1e3;
    vec4 sum = vec4(0.0);
    float weights = 0.0;
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            ivec2 tap = texel + ivec2(x, y) * step;
            bool inside = all(greaterThanEqual(tap, ivec2(0))) && all(lessThan(tap, ivec2(image_size.xy)));
            ivec2 tap_center = view_texel(tap);
            float tap_depth = read_depth(tap_center);
            if (inside && tap_depth != settings.y) {
                float tap_distance = haylen_view_distance(tap_depth, view_size, view_offsets, view_depth);
                vec3 tap_normal = haylen_unfold_normal(texelFetch(haylen_layer_sampler(normals_image, normals_sampler), haylen_layer_texel(tap_center), 0).rg);
                vec2 spline = vec2(3.0 / 8.0, 3.0 / 8.0);
                spline.x = abs(x) == 1 ? 0.25 : (abs(x) == 2 ? 1.0 / 16.0 : spline.x);
                spline.y = abs(y) == 1 ? 0.25 : (abs(y) == 2 ? 1.0 / 16.0 : spline.y);
                float same_depth = exp(-abs(tap_distance - distance) / (0.03 * distance * float(step) + 1e-4));
                float same_facing = pow(max(dot(normal, tap_normal), 0.0), 32.0);
                vec2 offset = vec2(float(x), float(y)) * float(step);
                float narrow = exp(-dot(offset, offset) / (2.0 * spread * spread));
                float weight = spline.x * spline.y * same_depth * same_facing * narrow;
                sum += read_noisy(tap) * weight;
                weights += weight;
            }
        }
    }

    frag_color = weights > 0.0 ? sum / weights : own;
}
#elif defined(HAYLEN_UPSAMPLE)
// Each pixel of the view takes the 16 pixels of the image around it, weighted by how near they lie and by how near their depth lies to its own, so the values of one surface never bleed onto another. An image of the size of the view keeps its values.
void main() {
    ivec2 texel = ivec2(gl_FragCoord.xy);
    float depth = read_depth(texel);
    if (depth == settings.y) {
        frag_color = vec4(blur.z);
        return;
    }

    if (image_size.z <= 1.0 && image_size.w <= 1.0) {
        frag_color = read_noisy(texel);
        return;
    }

    float distance = haylen_view_distance(depth, view_size, view_offsets, view_depth);
    vec2 center = gl_FragCoord.xy / image_size.zw - 0.5;
    ivec2 base = ivec2(floor(center)) - 1;
    ivec2 last = ivec2(image_size.xy) - 1;
    vec4 sum = vec4(0.0);
    float weights = 0.0;
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            ivec2 tap = clamp(base + ivec2(x, y), ivec2(0), last);
            float tap_depth = read_depth(view_texel(tap));
            if (tap_depth != settings.y) {
                float tap_distance = haylen_view_distance(tap_depth, view_size, view_offsets, view_depth);
                vec2 offset = vec2(tap) - center;
                float weight = exp(-0.5 * dot(offset, offset)) * exp(-abs(tap_distance - distance) / (0.05 * distance)) + 1e-5;
                sum += read_noisy(tap) * weight;
                weights += weight;
            }
        }
    }

    frag_color = weights > 0.0 ? sum / weights : vec4(blur.z);
}
#else
// The history follows the motion of the pixel to where its surface lay in the frame before, and holds only where the depth of that frame shows the same surface there and the view held its frame before. It is clipped to the mean of the values around the pixel within the spread they show, so a surface that changed takes its new values at once. While the view holds still, the history holds the same surfaces as the frame, whose noise alone changed, so it gathers their plain average without a test or a clip.
void main() {
    ivec2 texel = ivec2(gl_FragCoord.xy);
    vec4 current = read_noisy(texel);
    if (settings.z < 0.5) {
        frag_color = current;
        return;
    }

    // A pixel of a view that holds still keeps its place, and gathers whatever it shows, since the jitter of the antialiasing may move it between a surface and the sky from one frame to the next.
    if (blur.y > 0.5) {
        frag_color = mix(current, texelFetch(haylen_layer_sampler(history_image, history_sampler), haylen_layer_texel(texel), 0), settings.x);
        return;
    }

    ivec2 center = view_texel(texel);
    float depth = read_depth(center);
    if (depth == settings.y) {
        frag_color = current;
        return;
    }

    // The history reads between its pixels at the place of the frame before, which a pixel that held still finds at its own middle, kept half a pixel inside the image.
    vec4 motion = texelFetch(haylen_layer_sampler(motion_image, motion_sampler), haylen_layer_texel(center), 0);
    vec2 place = clamp(vec2(texel) + 0.5 - motion.xy / image_size.zw, vec2(0.5), image_size.xy - 0.5) / image_size.xy;
    vec2 previous_pixel = vec2(center) + 0.5 - motion.xy;
    if (any(lessThan(previous_pixel, vec2(0.0))) || any(greaterThanEqual(previous_pixel, view_size.xy)) || motion.z <= 0.0) {
        frag_color = current;
        return;
    }

    float seen = texelFetch(haylen_layer_sampler(previous_depth_image, previous_depth_sampler), haylen_layer_texel(ivec2(previous_pixel)), 0).r;
    float seen_distance = seen == settings.y ? 1e30 : haylen_view_distance(seen, previous_size, previous_offsets, previous_depth);
    if (abs(seen_distance - motion.z) > 0.05 * motion.z + 0.02) {
        frag_color = current;
        return;
    }

    vec4 mean = vec4(0.0);
    vec4 square = vec4(0.0);
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec4 value = read_noisy(texel + ivec2(x, y));
            mean += value;
            square += value * value;
        }
    }
    mean /= 9.0;
    vec4 spread = sqrt(max(square / 9.0 - mean * mean, vec4(0.0)));

    vec4 history = textureLod(haylen_layer_sampler(history_image, history_sampler), haylen_layer_point(place), 0.0);
    history = clamp(history, mean - spread * 1.5, mean + spread * 1.5);
    frag_color = mix(current, history, settings.x);
}
#endif
@end

@program denoise3d stereo3d_vs denoise3d_fs
@variants denoise3d [spatial|upsample] [stereo]
