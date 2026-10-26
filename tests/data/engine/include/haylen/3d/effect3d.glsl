// The effect materials of 3D views, shaders of an app or a plugin that measure the light of the screen on the surfaces of a view before they light themselves, such as an ambient occlusion, reflections or indirect light. A source includes this file and is written as a post material of `haylen/3d/post3d.glsl` is: it pastes `haylen_post3d_fragment` into its fragment stage, defines `vec4 haylen_post(HaylenPost p)`, which returns what the pixel takes, pastes `haylen_post3d_main` after it and declares one program with the vertex stage `haylen_post3d_vs`. The surfaces have no light yet, so the first pass reads white from `p.color`, and `haylen_post_read_light` reads white in every pass. A stage that reads the depth, the normals or the motion of the view pastes `haylen_post3d_depth`, `haylen_post3d_normals` or `haylen_post3d_motion`, one that turns directions, spreads its samples by noise or places points pastes `haylen_effect3d_frame`, and one that reads the light of the frame before pastes `haylen_effect3d_light`, which holds what `haylen_effect3d_frame` gives. The uniform blocks of the source start at binding 3 and its textures at binding 6. An occlusion returns in its red channel the share of the light of the sky that reaches the pixel, and reflections and indirect light return light without exposure, premultiplied by the share in its alpha that it replaces of the light of the sky.
@include haylen/3d/post3d.glsl

@block haylen_effect3d_frame
// The rows of the turn of the world into the space of the camera, the columns of the matrix that takes a point of the space of the camera to the clip space of the frame before, and the frame: the number that turns the noise, which stays 0 in an effect that gathers no frames, and 1 when the view holds its frame before. A view of two eyes holds the rows and the columns of each eye in arrays of two, which the names of one view read for the eye of the pixel.
#ifdef HAYLEN_STEREO
layout(binding=2) uniform haylen_effect3d_params {
    vec4 haylen_effect_eye_turn_x[2];
    vec4 haylen_effect_eye_turn_y[2];
    vec4 haylen_effect_eye_turn_z[2];
    vec4 haylen_effect_eye_reproject_x[2];
    vec4 haylen_effect_eye_reproject_y[2];
    vec4 haylen_effect_eye_reproject_z[2];
    vec4 haylen_effect_eye_reproject_w[2];
    vec4 haylen_effect_info;
};
#define haylen_effect_turn_x haylen_effect_eye_turn_x[haylen_eye]
#define haylen_effect_turn_y haylen_effect_eye_turn_y[haylen_eye]
#define haylen_effect_turn_z haylen_effect_eye_turn_z[haylen_eye]
#define haylen_effect_reproject_x haylen_effect_eye_reproject_x[haylen_eye]
#define haylen_effect_reproject_y haylen_effect_eye_reproject_y[haylen_eye]
#define haylen_effect_reproject_z haylen_effect_eye_reproject_z[haylen_eye]
#define haylen_effect_reproject_w haylen_effect_eye_reproject_w[haylen_eye]
#else
layout(binding=2) uniform haylen_effect3d_params {
    vec4 haylen_effect_turn_x;
    vec4 haylen_effect_turn_y;
    vec4 haylen_effect_turn_z;
    vec4 haylen_effect_reproject_x;
    vec4 haylen_effect_reproject_y;
    vec4 haylen_effect_reproject_z;
    vec4 haylen_effect_reproject_w;
    vec4 haylen_effect_info;
};
#endif

// Turns a direction of the world, such as the one that `haylen_post_normal` reads, into the space of the camera, which `haylen_post_position` gives points in.
vec3 haylen_effect_turn(vec3 direction) {
    return vec3(dot(haylen_effect_turn_x.xyz, direction), dot(haylen_effect_turn_y.xyz, direction), dot(haylen_effect_turn_z.xyz, direction));
}

// A number from 0 to 1 for a pixel, spread evenly among the pixels around it, which changes in every frame of an effect with a denoiser and stays in one without it. Each value of the shift gives another number for the same pixel, such as 0 for the angle of a ray and 31 for its length.
float haylen_effect_noise(HaylenPost p, float shift) {
    vec2 place = floor(p.pixel) + haylen_post_image_place.xy * haylen_post_size.xy / haylen_post_view_size.xy;
    vec2 moved = place + shift + haylen_effect_info.x * 5.588238;
    return fract(52.9829189 * fract(dot(moved, vec2(0.06711056, 0.00583715))));
}

// The place from 0 to 1 on the image where a point of the space of the camera lands, with 1 in the third number where the image shows that place, and 0 where the point lies behind the camera or lands outside the image.
vec3 haylen_effect_project(vec3 point) {
    if (haylen_post_view_offsets.z * point.z + haylen_post_view_offsets.w <= 0.0) {
        return vec3(0.0);
    }

    vec2 place = haylen_view_pixel(point, haylen_post_view_size, haylen_post_view_projection, haylen_post_view_offsets) / haylen_post_view_size.xy;
    bool inside = all(greaterThanEqual(place, vec2(0.0))) && all(lessThan(place, vec2(1.0)));
    return vec3(place, inside ? 1.0 : 0.0);
}
@end

@block haylen_effect3d_light
@include_block haylen_effect3d_frame
layout(binding=5) uniform haylen_layer_texture haylen_effect_light;
layout(binding=5) uniform sampler haylen_effect_light_sampler;

// The light without exposure that the view showed in the frame before at a point of the space of the camera of this frame, with 1 in its alpha, or 0 in every number in the first frame of a view, after a cut of its camera and where the point lay outside the image of that frame.
vec4 haylen_effect_read_light(vec3 point) {
    vec4 clip = haylen_effect_reproject_x * point.x + haylen_effect_reproject_y * point.y + haylen_effect_reproject_z * point.z + haylen_effect_reproject_w;
    if (haylen_effect_info.y < 0.5 || clip.w <= 0.0) {
        return vec4(0.0);
    }

    vec2 place = vec2(clip.x, -clip.y) / clip.w * 0.5 + 0.5;
    if (any(lessThan(place, vec2(0.0))) || any(greaterThan(place, vec2(1.0)))) {
        return vec4(0.0);
    }

    vec2 kept = clamp(place * haylen_post_view_size.xy, vec2(0.5), haylen_post_view_size.xy - 0.5) / haylen_post_view_size.xy;
    return vec4(textureLod(haylen_layer_sampler(haylen_effect_light, haylen_effect_light_sampler), haylen_layer_point(kept), 0.0).rgb, 1.0);
}
@end
