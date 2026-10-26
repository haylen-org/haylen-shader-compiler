// The effects of a camera over the light of a 3D view. Every program places a pixel in the whole image that the view draws a part of, with `place`, the left and top edges of the view in the image and 1 over the size of the image, and `view`, the size of the view in pixels and, in its fourth number, 1 where its light is compressed as x / (1 + x), as in a view of 8 bits. The program `lens3d` bends the image as a lens does, splits its colors at the edges, sharpens it, darkens its corners and adds the grain of film in one pass. The programs of the depth of field measure the blur of each pixel from its distance or its place into an image of half the size with `dof3d_coc`, gather the light of a disc or of the shape of the blades of an aperture around each pixel of that image with `dof3d_gather`, and mix the blurred light over the light of the view with `dof3d_combine`. The program `motion3d` blurs each pixel along the motion of what it shows, and `radial3d` blurs each pixel around a center or toward it. Every program also compiles with `stereo`, which draws both eyes of a view of two eyes at once, each in its own layer of the images, and whose depth of field reads the numbers of each eye.
@include haylen/3d/stereo3d.glsl
@include haylen/3d/view3d.glsl
@include haylen/3d/tone3d.glsl

@block haylen_camera3d
// The place of the pixel in the whole image, in pixels from its top-left corner.
vec2 camera3d_image_pixel(vec4 place) {
    return place.xy + gl_FragCoord.xy;
}

vec3 camera3d_read(haylen_layer_texture image, sampler lookup, vec2 pixel, vec4 view) {
    vec3 color = textureLod(haylen_layer_sampler(image, lookup), haylen_layer_point(pixel / view.xy), 0.0).rgb;
    return view.w > 0.5 ? haylen_expand_light(color) : color;
}

vec3 camera3d_store(vec3 color, vec4 view) {
    return view.w > 0.5 ? color / (1.0 + color) : color;
}

// Shortens a move to the most pixels that the view may read away from a pixel, where `reach` is above 0.
vec2 camera3d_bound(vec2 move, float reach) {
    float size = length(move);
    return reach > 0.0 && size > reach ? move * (reach / size) : move;
}
@end

@fs lens3d_fs
@include_block haylen_stereo3d
// The lens: the split of the colors as a share of half the height of the image at its corners, the bend, which bulges the image out below 0 and pinches it in above 0, the scale that fills the view again after the bend, and the share of sharpening. The vignette: its darkening, the share of the way from the middle of each edge that it fades over and how round it is, from the shape of the image at 0 to a circle at 1. The grain: its strength, its size in pixels, its seed, which changes every frame unless the motion is reduced, and the most pixels the view reads away from a pixel, 0 for no bound.
layout(binding=0) uniform lens3d_params {
    vec4 place;
    vec4 view;
    vec4 lens;
    vec4 vignette;
    vec4 grain;
};
layout(binding=0) uniform haylen_layer_texture light_image;
layout(binding=0) uniform sampler light_sampler;

out vec4 frag_color;

@include_block haylen_expand3d
@include_block haylen_camera3d

float lens3d_noise(vec2 cell) {
    vec3 seeded = fract(vec3(cell.xyx) * 0.1031 + grain.z * 0.6180339);
    seeded += dot(seeded, seeded.yzx + 33.33);
    return fract((seeded.x + seeded.y) * seeded.z);
}

void main() {
    vec2 size = 1.0 / place.zw;
    vec2 half_size = size * 0.5;
    vec2 aspect = vec2(half_size.x / half_size.y, 1.0);
    vec2 from_center = (camera3d_image_pixel(place) - half_size) / half_size.y;
    float corner = dot(aspect, aspect);
    float spread = dot(from_center, from_center) / corner;
    vec2 bent = from_center * (1.0 + lens.y * spread) * lens.z;

    vec2 move = camera3d_bound((bent - from_center) * half_size.y, grain.w);
    vec2 split = camera3d_bound(bent * lens.x * half_size.y, grain.w);
    vec2 at = gl_FragCoord.xy + move;
    vec3 center = camera3d_read(light_image, light_sampler, at, view);
    vec3 color = vec3(camera3d_read(light_image, light_sampler, at + split, view).r, center.g, camera3d_read(light_image, light_sampler, at - split, view).b);

    if (lens.w > 0.0) {
        vec3 around = camera3d_read(light_image, light_sampler, at + vec2(1.0, 0.0), view) + camera3d_read(light_image, light_sampler, at - vec2(1.0, 0.0), view) + camera3d_read(light_image, light_sampler, at + vec2(0.0, 1.0), view) + camera3d_read(light_image, light_sampler, at - vec2(0.0, 1.0), view);
        color = max(color + (center - around * 0.25) * lens.w, vec3(0.0));
    }

    if (vignette.x > 0.0) {
        float reach = length(from_center / mix(aspect, vec2(1.0), vignette.z));
        color *= 1.0 - vignette.x * smoothstep(1.0 - vignette.y, 1.0, reach);
    }

    if (grain.x > 0.0) {
        float noise = lens3d_noise(floor(camera3d_image_pixel(place) / grain.y)) - 0.5;
        color *= max(1.0 + noise * 2.0 * grain.x, 0.0);
    }

    float alpha = texelFetch(haylen_layer_sampler(light_image, light_sampler), haylen_layer_texel(ivec2(gl_FragCoord.xy)), 0).a;
    frag_color = vec4(camera3d_store(color, view), alpha);
}
@end

@fs dof3d_coc_fs
@include_block haylen_stereo3d
// The focus: the mode, 0 for the distance of the settings, 1 for the lens of a physical camera and 2 for a band of the image, the distance in focus in meters and the half width of the sharp band in meters or as a share of the height of the image. The transitions: the meters over which the blur grows in front of the band and behind it, or the share of the height of the image over which it grows away from the band, and the most blur, in pixels of the half image. The lens: its focal length in meters, the width of its aperture in meters and the height of its sensor in meters. The band: its middle as a share of the height of the image from the top. The numbers that place the pixels of the view follow, four rows for each eye in a view of two eyes.
layout(binding=0) uniform haylen_dof3d_coc_params {
    vec4 place;
    vec4 view;
    vec4 focus;
    vec4 transitions;
    vec4 lens;
    vec4 band;
#ifdef HAYLEN_STEREO
    vec4 eye_reconstruction[8];
#else
    vec4 view_size;
    vec4 view_projection;
    vec4 view_offsets;
    vec4 view_depth;
#endif
};
#ifdef HAYLEN_STEREO
#define view_size eye_reconstruction[haylen_eye * 4]
#define view_offsets eye_reconstruction[haylen_eye * 4 + 2]
#define view_depth eye_reconstruction[haylen_eye * 4 + 3]
#endif
layout(binding=0) uniform haylen_layer_texture light_image;
layout(binding=0) uniform sampler light_sampler;
@sample_type depth_image depth
@sampler_type depth_sampler nonfiltering
layout(binding=1) uniform haylen_layer_texture depth_image;
layout(binding=1) uniform sampler depth_sampler;

out vec4 frag_color;

@include_block haylen_expand3d
@include_block haylen_view3d
@include_block haylen_camera3d

// The blur of a pixel of the view, in pixels of the half image, below 0 in front of the focus.
float dof3d_blur(ivec2 pixel) {
    if (focus.x > 1.5) {
        float across = abs((place.y + float(pixel.y)) * place.w - band.x);
        return clamp((across - focus.z) / transitions.x, 0.0, 1.0) * transitions.z;
    }

    float depth = texelFetch(haylen_layer_sampler(depth_image, depth_sampler), haylen_layer_texel(min(pixel, ivec2(view.xy) - 1)), 0).r;
    float distance = haylen_view_distance(depth, view_size, view_offsets, view_depth);
    if (focus.x > 0.5) {
        float circle = lens.y * lens.x * (distance - focus.y) / max(distance * (focus.y - lens.x), 1e-6);
        float pixels = circle / lens.z / place.w * 0.5;
        return clamp(pixels, -transitions.z, transitions.z);
    }

    float far_blur = clamp((distance - focus.y - focus.z) / transitions.y, 0.0, 1.0);
    float near_blur = clamp((focus.y - focus.z - distance) / transitions.x, 0.0, 1.0);
    return (far_blur - near_blur) * transitions.z;
}

void main() {
    ivec2 first = ivec2(gl_FragCoord.xy) * 2;
    vec2 middle = vec2(first) + 1.0;
    vec3 color = camera3d_read(light_image, light_sampler, middle, view);
    float blur = dof3d_blur(first);
    blur = abs(dof3d_blur(first + ivec2(1, 0))) > abs(blur) ? dof3d_blur(first + ivec2(1, 0)) : blur;
    blur = abs(dof3d_blur(first + ivec2(0, 1))) > abs(blur) ? dof3d_blur(first + ivec2(0, 1)) : blur;
    blur = abs(dof3d_blur(first + ivec2(1, 1))) > abs(blur) ? dof3d_blur(first + ivec2(1, 1)) : blur;
    frag_color = vec4(color, blur);
}
@end

@fs dof3d_gather_fs
@include_block haylen_stereo3d
// The settings: 1 over the size of the half image, the most blur in its pixels, and the blades of the aperture, 0 for a round one. The light of a pixel takes the light of every pixel of the disc around it whose own blur reaches it, and a pixel behind the focus takes no light from what lies behind it unless it is blurred too, so a sharp edge stays sharp in front of a blurred background.
layout(binding=0) uniform dof3d_gather_params {
    vec4 settings;
};
layout(binding=0) uniform haylen_layer_texture coc_image;
layout(binding=0) uniform sampler coc_sampler;

out vec4 frag_color;

const int kSamples = 48;
const float kGoldenAngle = 2.39996323;

void main() {
    vec2 at = gl_FragCoord.xy;
    vec4 center = textureLod(haylen_layer_sampler(coc_image, coc_sampler), haylen_layer_point(at * settings.xy), 0.0);
    float own = abs(center.a);
    vec3 sum = center.rgb;
    float weight = 1.0;
    float reached = own;
    for (int index = 0; index < kSamples; ++index) {
        float angle = float(index) * kGoldenAngle;
        float radius = sqrt((float(index) + 0.5) / float(kSamples)) * settings.z;
        if (settings.w > 2.5) {
            float side = 6.28318531 / settings.w;
            radius *= cos(side * 0.5) / cos(mod(angle, side) - side * 0.5);
        }
        vec4 other = textureLod(haylen_layer_sampler(coc_image, coc_sampler), haylen_layer_point((at + vec2(cos(angle), sin(angle)) * radius) * settings.xy), 0.0);
        float spread = other.a < center.a ? abs(other.a) : min(abs(other.a), own);
        float share = clamp(spread - radius + 1.0, 0.0, 1.0);
        sum += other.rgb * share;
        weight += share;
        if (other.a < 0.0 && share > 0.0) {
            reached = max(reached, abs(other.a));
        }
    }
    frag_color = vec4(sum / weight, clamp(reached - 0.5, 0.0, 1.0));
}
@end

@fs dof3d_combine_fs
@include_block haylen_stereo3d
layout(binding=0) uniform dof3d_combine_params {
    vec4 place;
    vec4 view;
    vec4 settings;
};
@sampler_type light_sampler nonfiltering
layout(binding=0) uniform haylen_layer_texture light_image;
layout(binding=0) uniform sampler light_sampler;
layout(binding=1) uniform haylen_layer_texture blur_image;
layout(binding=1) uniform sampler blur_sampler;

out vec4 frag_color;

@include_block haylen_expand3d
@include_block haylen_camera3d

void main() {
    vec4 light = texelFetch(haylen_layer_sampler(light_image, light_sampler), haylen_layer_texel(ivec2(gl_FragCoord.xy)), 0);
    vec4 blurred = textureLod(haylen_layer_sampler(blur_image, blur_sampler), haylen_layer_point(gl_FragCoord.xy * settings.xy), 0.0);
    vec3 color = view.w > 0.5 ? haylen_expand_light(light.rgb) : light.rgb;
    frag_color = vec4(camera3d_store(mix(color, blurred.rgb, blurred.a), view), light.a);
}
@end

@fs motion3d_fs
@include_block haylen_stereo3d
// The settings: the share of the motion of a frame that the shutter keeps, the most pixels a pixel blurs over, and the lookups along the motion.
layout(binding=0) uniform motion3d_params {
    vec4 place;
    vec4 view;
    vec4 settings;
};
layout(binding=0) uniform haylen_layer_texture light_image;
layout(binding=0) uniform sampler light_sampler;
@sampler_type motion_sampler nonfiltering
layout(binding=1) uniform haylen_layer_texture motion_image;
layout(binding=1) uniform sampler motion_sampler;

out vec4 frag_color;

@include_block haylen_expand3d
@include_block haylen_camera3d

void main() {
    vec2 motion = texelFetch(haylen_layer_sampler(motion_image, motion_sampler), haylen_layer_texel(ivec2(gl_FragCoord.xy)), 0).rg;
    vec2 move = camera3d_bound(motion * settings.x, settings.y);
    float alpha = texelFetch(haylen_layer_sampler(light_image, light_sampler), haylen_layer_texel(ivec2(gl_FragCoord.xy)), 0).a;
    int count = int(settings.z);
    vec3 sum = vec3(0.0);
    for (int index = 0; index < count; ++index) {
        float along = (float(index) + 0.5) / float(count) - 0.5;
        sum += camera3d_read(light_image, light_sampler, gl_FragCoord.xy + move * along, view);
    }
    frag_color = vec4(camera3d_store(sum / float(count), view), alpha);
}
@end

@fs radial3d_fs
@include_block haylen_stereo3d
// The settings: the mode, 0 to spin around the center and 1 to zoom toward it, the strength, as the angle of the spin in radians or the share of the way to the center, the lookups, and the most pixels a pixel blurs over. The center: its place as a share of the size of the image from its top-left corner.
layout(binding=0) uniform radial3d_params {
    vec4 place;
    vec4 view;
    vec4 settings;
    vec4 center;
};
layout(binding=0) uniform haylen_layer_texture light_image;
layout(binding=0) uniform sampler light_sampler;

out vec4 frag_color;

@include_block haylen_expand3d
@include_block haylen_camera3d

void main() {
    vec2 pixel = camera3d_image_pixel(place);
    vec2 away = pixel - center.xy / place.zw;
    float alpha = texelFetch(haylen_layer_sampler(light_image, light_sampler), haylen_layer_texel(ivec2(gl_FragCoord.xy)), 0).a;
    int count = int(settings.z);
    vec3 sum = vec3(0.0);
    for (int index = 0; index < count; ++index) {
        float along = (float(index) + 0.5) / float(count) - 0.5;
        vec2 target = away;
        if (settings.x < 0.5) {
            float angle = along * settings.y;
            target = mat2(cos(angle), sin(angle), -sin(angle), cos(angle)) * away;
        } else {
            target = away * (1.0 - (along + 0.5) * settings.y);
        }
        vec2 move = camera3d_bound(target - away, settings.w);
        sum += camera3d_read(light_image, light_sampler, gl_FragCoord.xy + move, view);
    }
    frag_color = vec4(camera3d_store(sum / float(count), view), alpha);
}
@end

@program lens3d stereo3d_vs lens3d_fs
@program dof3d_coc stereo3d_vs dof3d_coc_fs
@program dof3d_gather stereo3d_vs dof3d_gather_fs
@program dof3d_combine stereo3d_vs dof3d_combine_fs
@program motion3d stereo3d_vs motion3d_fs
@program radial3d stereo3d_vs radial3d_fs
@variants lens3d [stereo]
@variants dof3d_coc [stereo]
@variants dof3d_gather [stereo]
@variants dof3d_combine [stereo]
@variants motion3d [stereo]
@variants radial3d [stereo]
