// The contact shadows of 3D views, which read the thin G-buffer of a view. The program `contact3d` marches a short ray from each surface toward each of up to three lights through the depth that the view sees, and keeps in a channel for each light the share of its light that no surface in front of the ray holds back, and `contact3d_apply`, compiled with `HAYLEN_APPLY`, writes those shares into the green, blue and alpha channels of the occlusion image. Both programs also compile with `stereo` for a view of two eyes, which draws both eyes at once into the layers of its images, each eye through its own numbers, turn and lights. Every lookup stays inside its image.
@feature apply HAYLEN_APPLY
@include haylen/3d/stereo3d.glsl
@include haylen/3d/view3d.glsl

@fs contact3d_fs
@include_block haylen_stereo3d

// The numbers of the view that place its pixels in the space of its camera, the rows of the turn of the world into the space of the camera, the settings: the length of the rays and the thickness that a surface takes behind what the view sees, in meters, the count of the lights and the depth that the depth image holds where no surface drew, the frame that moves the starts of the steps with the offset of the pixels from their place in the whole image that the view draws a part of and the most pixels that a step lands away from its pixel, 0 for no bound, and for each light the direction its light travels or its position in the space of the camera, with 1 in the last number for a position. A view of two eyes holds the numbers, the rows of the turn and the lights of each eye in arrays, the lights of the first eye before those of the second, which the names of one view read for the eye of the pixel.
layout(binding=0) uniform haylen_contact3d_params {
#ifdef HAYLEN_STEREO
    vec4 eye_size[2];
    vec4 eye_projection[2];
    vec4 eye_offsets[2];
    vec4 eye_depth[2];
    vec4 eye_x[2];
    vec4 eye_y[2];
    vec4 eye_z[2];
#else
    vec4 view_size;
    vec4 view_projection;
    vec4 view_offsets;
    vec4 view_depth;
    vec4 view_x;
    vec4 view_y;
    vec4 view_z;
#endif
    vec4 settings;
    vec4 noise;
#ifdef HAYLEN_STEREO
    vec4 eye_lights[6];
#else
    vec4 lights[3];
#endif
};

#ifdef HAYLEN_STEREO
#define view_size eye_size[haylen_eye]
#define view_projection eye_projection[haylen_eye]
#define view_offsets eye_offsets[haylen_eye]
#define view_depth eye_depth[haylen_eye]
#define view_x eye_x[haylen_eye]
#define view_y eye_y[haylen_eye]
#define view_z eye_z[haylen_eye]
#define view_light(index) eye_lights[haylen_eye * 3 + (index)]
#else
#define view_light(index) lights[index]
#endif

#ifdef HAYLEN_APPLY
@sampler_type shadows_sampler nonfiltering
layout(binding=2) uniform haylen_layer_texture shadows_image;
layout(binding=2) uniform sampler shadows_sampler;
#else
@sample_type depth_image depth
@sampler_type depth_sampler nonfiltering
layout(binding=0) uniform haylen_layer_texture depth_image;
layout(binding=0) uniform sampler depth_sampler;
@sampler_type normals_sampler nonfiltering
layout(binding=1) uniform haylen_layer_texture normals_image;
layout(binding=1) uniform sampler normals_sampler;
#endif

out vec4 frag_color;

@include_block haylen_view3d

#ifdef HAYLEN_APPLY
void main() {
    vec4 shares = texelFetch(haylen_layer_sampler(shadows_image, shadows_sampler), haylen_layer_texel(clamp(ivec2(gl_FragCoord.xy), ivec2(0), ivec2(view_size.xy) - 1)), 0);
    frag_color = vec4(1.0, shares.rgb);
}
#else
// The steps along each ray.
const int kSteps = 12;

float read_depth(ivec2 texel) {
    return texelFetch(haylen_layer_sampler(depth_image, depth_sampler), haylen_layer_texel(clamp(texel, ivec2(0), ivec2(view_size.xy) - 1)), 0).r;
}

float pixel_noise(vec2 pixel, float frame) {
    vec2 moved = pixel + frame * vec2(5.588238, 5.588238);
    return fract(52.9829189 * fract(dot(moved, vec2(0.06711056, 0.00583715))));
}

// The share of the light that reaches the point along the ray toward the light: the ray starts a little off the surface along its normal, and a surface that the view sees in front of a step, within the thickness behind it, holds the light back, fading toward the end of the ray so the shadow never ends at a hard line. A ray that leaves the view or the reach of a tile finds nothing.
float march(vec3 p, vec3 n, vec3 toward, float start, vec2 pixel) {
    float reach = settings.x;
    vec3 origin = p + n * (0.01 * reach) + toward * (0.02 * reach);
    float share = 1.0;
    bool marching = true;
    for (int index = 0; index < kSteps && marching; ++index) {
        float travel = (float(index) + start) / float(kSteps);
        vec3 point = origin + toward * (reach * travel);
        vec2 landing = haylen_view_pixel(point, view_size, view_projection, view_offsets);
        bool inside = view_offsets.z * point.z + view_offsets.w > 0.0 && all(greaterThanEqual(landing, vec2(0.0))) && all(lessThan(landing, view_size.xy)) && (noise.w <= 0.0 || distance(landing, pixel) <= noise.w);
        float seen = read_depth(ivec2(landing));
        float behind = -point.z - haylen_view_distance(seen, view_size, view_offsets, view_depth);
        bool met = inside && seen != settings.w && behind > 0.002 * -point.z && behind < settings.y;
        share = met ? travel * travel : share;
        marching = inside && !met;
    }
    return share;
}

void main() {
    ivec2 texel = ivec2(gl_FragCoord.xy);
    float depth = read_depth(texel);
    if (depth == settings.w) {
        frag_color = vec4(1.0);
        return;
    }

    vec3 p = haylen_view_position(vec2(texel) + 0.5, depth, view_size, view_projection, view_offsets, view_depth);
    vec3 world_normal = haylen_unfold_normal(texelFetch(haylen_layer_sampler(normals_image, normals_sampler), haylen_layer_texel(texel), 0).rg);
    vec3 n = normalize(vec3(dot(view_x.xyz, world_normal), dot(view_y.xyz, world_normal), dot(view_z.xyz, world_normal)));
    if (dot(n, p) > 0.0) {
        n = -n;
    }

    float start = pixel_noise(gl_FragCoord.xy + noise.yz, noise.x);
    vec4 shares = vec4(1.0);
    int count = int(settings.z + 0.5);
    for (int index = 0; index < 3; ++index) {
        if (index >= count) {
            break;
        }

        vec4 light = view_light(index);
        vec3 toward = light.w > 0.5 ? normalize(light.xyz - p) : -light.xyz;
        if (dot(toward, n) > 0.0) {
            // The share takes its channel through a mask, since the compiler of Direct3D writes no component of a vector by an index that varies.
            vec4 channel = vec4(equal(ivec4(0, 1, 2, 3), ivec4(index)));
            shares = mix(shares, vec4(march(p, n, toward, start, vec2(texel) + 0.5)), channel);
        }
    }

    frag_color = shares;
}
#endif
@end

@program contact3d stereo3d_vs contact3d_fs
@variants contact3d [apply] [stereo]
