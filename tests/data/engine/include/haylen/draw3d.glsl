// The blocks that every program that draws the meshes of 3D views shares, the surface contract of `haylen/surface3d.glsl` and the raw shaders of `haylen/raw3d.glsl` alike, which a program pastes in with `@include_block`: the block of the view and the data of each instance in its vertex stage, and the block of the draw and the header of the lights of the view in its fragment stage, at the slots where the 3D renderer binds them.
@block haylen_view_block3d
// The block of the view: the matrix from the world to clip space, the row that gives the depth of a point along the camera, for logarithmic depth the two numbers that turn that depth into the depth of clip space, the matrix and the row of the frame before, the size of the view in pixels, the position of the camera, the time of the world in seconds, the right axis of the camera, the time of the world in the frame before and the up axis of the camera, which a shadow map of a light takes from the view it draws for, so a surface that faces the camera casts the shadow of what the camera sees.
layout(binding=0) uniform haylen_surface_view {
    mat4 haylen_view_projection;
    vec4 haylen_view_depth_row;
    vec4 haylen_clip_depth;
    mat4 haylen_previous_view_projection;
    vec4 haylen_previous_depth_row;
    vec4 haylen_view_pixels;
    vec3 haylen_view_eye;
    float haylen_view_time;
    vec3 haylen_view_right;
    float haylen_view_previous_time;
    vec4 haylen_view_up;
};
@end

@block haylen_instance3d
// The data of the instance, which the renderer keeps for every instance of a world, and for every member of a batch: the rows of its world matrix, its tint in linear light, the rows of its world matrix in the frame before, and for a skinned or morphed mesh the texel of the directory of its palette and its weights in the deformation image of its world, which the copies of a batch share with their instance. A device with storage buffers keeps the records of 29 floats, which match `kInstanceRecordSize` of the renderer, in a storage buffer, and a vertex buffer that steps once for each instance gives the index of the record of each instance, while the other devices take the records themselves from that vertex buffer.
#ifdef HAYLEN_STORAGE_BUFFERS
in uint haylen_instance_index;
layout(binding=2) readonly buffer haylen_instance_records {
    float haylen_instance_floats[];
};

vec4 haylen_instance_row0;
vec4 haylen_instance_row1;
vec4 haylen_instance_row2;
vec4 haylen_instance_tint;
#ifdef HAYLEN_MOTION
vec4 haylen_previous_row0;
vec4 haylen_previous_row1;
vec4 haylen_previous_row2;
#endif
#if defined(HAYLEN_SKIN) || defined(HAYLEN_MORPH)
float haylen_instance_deform;
#endif

vec4 haylen_instance_vector(int first) {
    return vec4(haylen_instance_floats[first], haylen_instance_floats[first + 1], haylen_instance_floats[first + 2], haylen_instance_floats[first + 3]);
}

void haylen_read_instance() {
    int first = int(haylen_instance_index) * 29;
    haylen_instance_row0 = haylen_instance_vector(first);
    haylen_instance_row1 = haylen_instance_vector(first + 4);
    haylen_instance_row2 = haylen_instance_vector(first + 8);
    haylen_instance_tint = haylen_instance_vector(first + 12);
#ifdef HAYLEN_MOTION
    haylen_previous_row0 = haylen_instance_vector(first + 16);
    haylen_previous_row1 = haylen_instance_vector(first + 20);
    haylen_previous_row2 = haylen_instance_vector(first + 24);
#endif
#if defined(HAYLEN_SKIN) || defined(HAYLEN_MORPH)
    haylen_instance_deform = haylen_instance_floats[first + 28];
#endif
}
#else
in vec4 haylen_instance_row0;
in vec4 haylen_instance_row1;
in vec4 haylen_instance_row2;
in vec4 haylen_instance_tint;
#ifdef HAYLEN_MOTION
in vec4 haylen_previous_row0;
in vec4 haylen_previous_row1;
in vec4 haylen_previous_row2;
#endif
#if defined(HAYLEN_SKIN) || defined(HAYLEN_MORPH)
in float haylen_instance_deform;
#endif
#endif

// The matrix of the rows of a world matrix, whose last row is that of an affine transform.
mat4 haylen_rows_matrix(vec4 row0, vec4 row1, vec4 row2) {
    return transpose(mat4(row0, row1, row2, vec4(0.0, 0.0, 0.0, 1.0)));
}

// The turn of the normals of the world matrix: the cofactors of its upper 3 by 3 part, which turn a normal as the inverse transposed matrix does up to a positive scale, signed by its determinant, so a mirrored instance keeps its normals facing out.
mat3 haylen_normal_matrix(mat4 model) {
    vec3 x = model[0].xyz;
    vec3 y = model[1].xyz;
    vec3 z = model[2].xyz;
    mat3 cofactors = mat3(cross(y, z), cross(z, x), cross(x, y));
    return dot(x, cross(y, z)) < 0.0 ? -cofactors : cofactors;
}
@end

@block haylen_draw_block3d
// The block of the draw: the alpha cutoff of the material, the distance in meters over which a soft surface fades, how the surface draws its alpha, 0 with an alpha of 1, 1 premultiplied over what lies behind it, 2 as the share of the samples of each pixel that it covers, 3 against the threshold of hashed alpha and 4 premultiplied and weighed by its distance for weighted transparency, and the turn of the noise of hashed alpha, below 0 for noise that stays on the surface, then the position of the camera and the time of the world in seconds, the four numbers that turn a depth of the depth image of the view into a distance along the camera, `(x * depth + y) / (z * depth + w)`, for the mask of outlines the style of the outline from 0 to 1 and the share of its distance by which a surface of the G-buffer may lie in front of the surface without hiding it, and for a surface that writes its depth the rows of the matrix from the world to clip space of the pass that give the depth of the framebuffer and the w of a point, and the eye of the pass with 1, or with 0 the direction that a pass of parallel rays, as the shadow map of the sun, looks along.
layout(binding=2) uniform haylen_surface_draw {
    vec4 haylen_draw_settings;
    vec3 haylen_draw_eye;
    float haylen_draw_time;
    vec4 haylen_draw_depth;
    vec4 haylen_draw_outline;
    vec4 haylen_draw_clip_depth;
    vec4 haylen_draw_clip_w;
    vec4 haylen_draw_ray;
};

#ifdef HAYLEN_MOMENTS
// The exponent that warps the depths of the exponential variance filter, the largest whose squares half floats hold, which the casters that write the moments and the surfaces that read them share.
const float kHaylenMomentsExponent = 5.54;
#endif

#if defined(HAYLEN_CASTER) && defined(HAYLEN_MOMENTS)
// The light of the moments of a caster of a variance filter: the position of a spot or point light with 1 over its range, whose casters write their distance from it over its range, or 0 in its fourth number for a cascade of the sun, whose casters write their depth from 0 at its near plane to 1 at its far one, and 1 in the first number of the settings for the exponential variance filter and in the second when depth is reversed.
layout(binding=3) uniform haylen_surface_moments {
    vec4 haylen_moments_light;
    vec4 haylen_moments_settings;
};

// The moments of the depth of a caster of a variance filter at a point of the world, from its depth in the shadow map, which the shadows of lit surfaces filter: the exponential moments of the warped depth, or the depth and its square, each kept as the half float nearest to it and what that half float misses.
vec4 haylen_caster_moments(vec3 world_position, float depth_written) {
    float cascade_depth = haylen_moments_settings.y > 0.5 ? 1.0 - depth_written : depth_written;
    float depth = haylen_moments_light.w > 0.0 ? length(world_position - haylen_moments_light.xyz) * haylen_moments_light.w : cascade_depth;
    if (haylen_moments_settings.x > 0.5) {
        float warped = depth * 2.0 - 1.0;
        float positive = exp(kHaylenMomentsExponent * warped);
        float negative = -exp(-kHaylenMomentsExponent * warped);
        return vec4(positive, positive * positive, negative, negative * negative);
    }

    // The square of the depth takes the spread of the depth over the pixel, which keeps a sloped surface from shadowing itself. Each moment keeps the half float nearest to it and what that half float misses, since the variance comes from the difference of two close moments, which one half float would lose, and the blur and the blend of the lookups add both parts alike.
    float across = dFdx(depth);
    float down = dFdy(depth);
    vec2 moments = vec2(depth, depth * depth + 0.25 * (across * across + down * down));
    vec2 nearest = unpackHalf2x16(packHalf2x16(moments));
    return vec4(nearest, moments - nearest);
}
#endif
@end

@block haylen_view_lights3d
// The header of the lights of the view: the position of the camera and the exposure of the view, the count of the lights without a position, which come first, and of those with one, with 1 in its third number for a view of 8 bits, the row of the view matrix that gives the depth of a point along the camera, the logarithmic depth of the view, 1 over its near distance, 1 over the base 2 logarithm of its far distance over its near one, and 1 when depth is reversed, the numbers that give the distance of a fragment from its position with logarithmic depth, the clusters of the lights with a position, the size of a tile in pixels, and their near distance, the scale of their slices and their far distance, and 1 in its first number when the effects of the view write the ambient occlusion into the occlusion image.
#ifndef HAYLEN_CASTER
layout(binding=3) uniform haylen_surface_lights {
    vec4 haylen_eye;
    vec4 haylen_light_counts;
    vec4 haylen_depth_row;
    vec4 haylen_log_depth_numbers;
    vec4 haylen_fragment_numbers;
    vec4 haylen_cluster_tiles;
    vec4 haylen_cluster_slices;
    vec4 haylen_screen_light;
};

// The light of a point as the image of the view keeps it: times the exposure of the view, brought into the gamut of sRGB with its hue kept for a view whose format holds no light below 0, such as a color of a texture of Display P3, and compressed as x / (1 + x) for a view of 8 bits, which its output expands, so light above white survives the bytes of its image. The stage pastes `haylen_gamut3d` of `haylen/tone3d.glsl` before it.
vec3 haylen_view_light(vec3 light) {
    vec3 shown = light * haylen_eye.w;
    if (haylen_light_counts.w > 0.5) {
        shown = haylen_fit_gamut(shown, vec3(0.2126, 0.7152, 0.0722));
    }
    if (haylen_light_counts.z > 0.5) {
        shown = shown / (1.0 + shown);
    }
    return shown;
}
#endif

#if defined(HAYLEN_SOFT) || defined(HAYLEN_TRANSMISSION) || defined(HAYLEN_OUTLINE)
// The depth of the opaque and masked surfaces of the view, which its G-buffer holds, one sample for each pixel, which a soft surface and the mask of outlines read through a sampler of their own and a transmissive surface through the sampler of single texels.
@sample_type haylen_view_depth depth
layout(binding=14) uniform texture2D haylen_view_depth;
#endif

// 1 over the distance along the camera of a depth of the depth image of the view, through its logarithm for a view of logarithmic depth and otherwise through the four numbers of the draw block, `(z * depth + w) / (x * depth + y)`, so the far plane of a projection without one gives 0, where nothing lies.
float haylen_scene_inverse_distance(float depth, vec4 numbers) {
#ifdef HAYLEN_LOG_DEPTH
    float spread = haylen_log_depth_numbers.z > 0.5 ? 1.0 - depth : depth;
    return haylen_log_depth_numbers.x * exp2(-spread / haylen_log_depth_numbers.y);
#else
    return (numbers.z * depth + numbers.w) / (numbers.x * depth + numbers.y);
#endif
}
#if defined(HAYLEN_SOFT) || defined(HAYLEN_OUTLINE)
@sampler_type haylen_view_depth_sampler nonfiltering
layout(binding=11) uniform sampler haylen_view_depth_sampler;
#endif
@end
