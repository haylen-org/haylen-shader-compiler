// The blocks that every program that draws the meshes of 3D views shares, the surface contract of `haylen/3d/surface3d.glsl` and the raw shaders of `haylen/3d/raw3d.glsl` alike, which a program pastes in with `@include_block`: the block of the view and the data of each instance in its vertex stage, and the block of the draw and the header of the lights of the view in its fragment stage, at the slots where the 3D renderer binds them.
@block haylen_view_block3d
@requires multiview feature=stereo
#ifdef HAYLEN_STEREO
// The block of a view of two eyes, which a pass of two views draws at once into the two layers of its images: for each eye the matrix from the world to clip space and its matrix in the frame before, the rows that give the depth of a point along that eye now and in the frame before, and its position, right axis and up axis, then what both eyes share, the two numbers of logarithmic depth, the size of each eye in pixels, the time of the world and its time in the frame before, and the matrix from the world to the clip space of the group camera that spans both eyes, whose clusters of lights both eyes read. The names of the block of one view read the values of the eye that the view index of the pass picks, so the hook of a surface shader reads the eye that it draws for.
layout(binding=0) uniform haylen_surface_view {
    mat4 haylen_eye_view_projection[2];
    mat4 haylen_eye_previous_view_projection[2];
    vec4 haylen_eye_depth_row[2];
    vec4 haylen_eye_previous_depth_row[2];
    vec4 haylen_eye_position[2];
    vec4 haylen_eye_right[2];
    vec4 haylen_eye_up[2];
    vec4 haylen_clip_depth;
    vec4 haylen_view_pixels;
    vec4 haylen_view_times;
    mat4 haylen_group_view_projection;
};

#define haylen_view_projection haylen_eye_view_projection[gl_ViewIndex]
#define haylen_previous_view_projection haylen_eye_previous_view_projection[gl_ViewIndex]
#define haylen_view_depth_row haylen_eye_depth_row[gl_ViewIndex]
#define haylen_previous_depth_row haylen_eye_previous_depth_row[gl_ViewIndex]
#define haylen_view_eye haylen_eye_position[gl_ViewIndex].xyz
#define haylen_view_right haylen_eye_right[gl_ViewIndex].xyz
#define haylen_view_up haylen_eye_up[gl_ViewIndex]
#define haylen_view_time haylen_view_times.x
#define haylen_view_previous_time haylen_view_times.y

// The eye that draws the vertex, 0 for the first and 1 for the second, by which the fragment stage reads the position of its eye and the layers of the images of the view.
flat out int haylen_stereo_layer;
#else
// The block of the view: the matrix from the world to clip space, the row that gives the depth of a point along the camera, for logarithmic depth the two numbers that turn that depth into the depth of clip space, the matrix and the row of the frame before, the size of the view in pixels and its pixels in a point of the screen, the position of the camera, the time of the world in seconds, the right axis of the camera, the time of the world in the frame before and the up axis of the camera, which a shadow map of a light takes from the view it draws for, so a surface that faces the camera casts the shadow of what the camera sees.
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
#endif
@end

@block haylen_instance3d
// The data of the instance, which the renderer keeps for every instance of a world, and for every member of a batch: the rows of its world matrix, its tint in linear light, the rows of its world matrix in the frame before, the four numbers of its custom data, and its links: for a skinned or morphed mesh the first texel of its directory in the deformation image of its world, which the copies of a batch share with their instance, the first texel and the count of its attributes, which `haylen/3d/attributes3d.glsl` reads, and its identity from 0 to 1, which tells it from the instances around it in the G-buffer. A device with storage buffers keeps the records of 36 floats, which match `kInstanceRecordSize` of the renderer, in a storage buffer, and a vertex buffer that steps once for each instance gives the index of the record of each instance, while the other devices take the records themselves from that vertex buffer. A surface that draws in shells also takes the shell of each copy, from 0 for the skin to 1 for the outermost, in the high 8 bits of its index or in a number after its record.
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
vec4 haylen_instance_custom_data;
vec4 haylen_instance_links;

vec4 haylen_instance_vector(int first) {
    return vec4(haylen_instance_floats[first], haylen_instance_floats[first + 1], haylen_instance_floats[first + 2], haylen_instance_floats[first + 3]);
}

#ifdef HAYLEN_SHELLS
float haylen_instance_shell;
#endif

void haylen_read_instance() {
#ifdef HAYLEN_SHELLS
    int first = int(haylen_instance_index & 0xFFFFFFu) * 36;
    haylen_instance_shell = float(haylen_instance_index >> 24u) / 255.0;
#else
    int first = int(haylen_instance_index) * 36;
#endif
    haylen_instance_row0 = haylen_instance_vector(first);
    haylen_instance_row1 = haylen_instance_vector(first + 4);
    haylen_instance_row2 = haylen_instance_vector(first + 8);
    haylen_instance_tint = haylen_instance_vector(first + 12);
#ifdef HAYLEN_MOTION
    haylen_previous_row0 = haylen_instance_vector(first + 16);
    haylen_previous_row1 = haylen_instance_vector(first + 20);
    haylen_previous_row2 = haylen_instance_vector(first + 24);
#endif
    haylen_instance_custom_data = haylen_instance_vector(first + 28);
    haylen_instance_links = haylen_instance_vector(first + 32);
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
in vec4 haylen_instance_custom_data;
in vec4 haylen_instance_links;
#ifdef HAYLEN_SHELLS
in float haylen_instance_shell;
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
// The block of the draw: the alpha cutoff of the material, the distance in meters over which a soft surface fades, how the surface draws its alpha, 0 with an alpha of 1, 1 premultiplied over what lies behind it, 2 as the share of the samples of each pixel that it covers, 3 against the threshold of hashed alpha and 4 premultiplied and weighed by its distance for weighted transparency, and the turn of the noise of hashed alpha, below 0 for noise that stays on the surface, then the position of the camera and the time of the world in seconds, the four numbers that turn a depth of the depth image of the view into a distance along the camera, `(x * depth + y) / (z * depth + w)`, for the mask of outlines the style of the outline from 0 to 1 and the share of its distance by which a surface of the G-buffer may lie in front of the surface without hiding it, or for a pick the number of the surface, the least alpha that it takes and 1 for the texel of the number or 2 for the one of the distance, and for a surface that writes its depth the rows of the matrix from the world to clip space of the pass that give the depth of the framebuffer and the w of a point, and the eye of the pass with 1, or with 0 the direction that a pass of parallel rays, as the shadow map of the sun, looks along, and the position of each eye of a pass of two views, then the eye that the camera of each view of the pass sees for, 0 for the left eye and 1 for the right, the view of a pass of one view first, and the render state of the material: 1 for a surface whose light is already multiplied by its alpha, 1 for flat shading and 1 for a dither of its light, and the layers of the instance that takes the decals, the lower and the upper 16 of their bits, with the share of the points that the surface draws while its level of detail changes, below 0 for the level that leaves and 0 for a surface that draws in full.
layout(binding=2) uniform haylen_surface_draw {
    vec4 haylen_draw_settings;
    vec3 haylen_draw_eye;
    float haylen_draw_time;
    vec4 haylen_draw_depth;
    vec4 haylen_draw_outline;
    vec4 haylen_draw_clip_depth;
    vec4 haylen_draw_clip_w;
    vec4 haylen_draw_ray;
    vec4 haylen_draw_eyes[2];
    vec4 haylen_draw_eye_sides;
    vec4 haylen_draw_material;
    vec4 haylen_draw_receiver;
};

#ifdef HAYLEN_STEREO
// The eye of a pass of two views that draws the fragment, which the vertex stage hands over, and its position, which every read of the eye of the draw takes in its place.
flat in int haylen_stereo_layer;
#define haylen_draw_eye haylen_draw_eyes[haylen_stereo_layer].xyz
#endif

// The eye that sees the fragment, 0 for the left eye and 1 for the right, which picks the half of a stereo image that it reads.
float haylen_draw_eye_index() {
#ifdef HAYLEN_STEREO
    return haylen_stereo_layer == 0 ? haylen_draw_eye_sides.x : haylen_draw_eye_sides.y;
#else
    return haylen_draw_eye_sides.x;
#endif
}

// The direction in which the pass sees a point of the world: from the camera of a view, the eye of a pass of two views or the light of a spot or point light, or along the parallel rays of the shadow map of the sun.
vec3 haylen_draw_ray_direction(vec3 world_position) {
#ifdef HAYLEN_STEREO
    return normalize(world_position - haylen_draw_eye);
#else
    return haylen_draw_ray.w > 0.5 ? normalize(world_position - haylen_draw_ray.xyz) : haylen_draw_ray.xyz;
#endif
}

// The exponent that warps the depths of the exponential variance filter, the largest whose squares half floats hold, which the casters that write the moments, the caustics that read their first moment and the surfaces that read them share.
const float kHaylenMomentsExponent = 5.54;

#if defined(HAYLEN_CASTER) && defined(HAYLEN_DEPTH_MOMENTS)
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
#if defined(HAYLEN_CASTER) && defined(HAYLEN_CAUSTICS)
// The tile of a caster that focuses the light it lets through into caustics: the projection of the tile, the matrix that takes a place of the tile with a depth of the shadow atlas back to the world, the depths of the near and far planes of the tile in the atlas, the light of the moments of a tile of a variance filter, its position with 1 over its range or 0 in its fourth number for a cascade, and where the depth behind a caster comes from, 0 in the first number for the atlas, 1 for the first moment of the variance filter and 2 for that of the exponential variance filter, with the first pixel of the tile in the transmittance map in its last two numbers.
layout(binding=3) uniform haylen_surface_caustics {
    mat4 haylen_caustics_clip;
    mat4 haylen_caustics_world;
    vec4 haylen_caustics_depths;
    vec4 haylen_caustics_light;
    vec4 haylen_caustics_source;
};

// The depths of the shadow atlas, which the transmittance map lies over at half its size, read texel by texel.
@sample_type haylen_caustics_atlas depth
layout(binding=15) uniform texture2D haylen_caustics_atlas;
@sampler_type haylen_caustics_sampler nonfiltering
layout(binding=8) uniform sampler haylen_caustics_sampler;

// The unblurred moments of a tile of a variance filter, from the first pixel of their image, which lies under the part of the transmittance map of the tile texel by texel.
@sample_type haylen_caustics_moments unfilterable_float
layout(binding=16) uniform texture2D haylen_caustics_moments;

// The most that a beam focuses, since the rays of a light of real size never meet at one point.
const float kHaylenCausticsFocus = 8.0;

// How much the light that a volume lets through at a point of its surface gathers on what lies behind it. The ray of the light bends into the volume by its index of refraction at the normal there, and the beam that the pixel takes, carried to the depth that the tile keeps behind it, narrows or widens across the light, so the light gathers where the bent rays meet and spreads where they part. The depth behind the point is the depth of the atlas, or the first moment of a variance filter, which is the mean depth of what lies behind the pixel. A point with nothing behind it focuses nothing.
float haylen_caustics_focus(vec3 world_position, vec3 normal, float ior) {
    vec4 clip = haylen_caustics_clip * vec4(world_position, 1.0);
    vec2 place = clip.xy / clip.w;
    vec4 near = haylen_caustics_world * vec4(place, haylen_caustics_depths.x, 1.0);
    vec4 far = haylen_caustics_world * vec4(place, haylen_caustics_depths.y, 1.0);
    vec3 l = normalize(far.xyz / far.w - near.xyz / near.w);
    float stored = texelFetch(sampler2D(haylen_caustics_atlas, haylen_caustics_sampler), ivec2(gl_FragCoord.xy * 2.0), 0).r;
    vec4 moments = texelFetch(sampler2D(haylen_caustics_moments, haylen_caustics_sampler), ivec2(gl_FragCoord.xy - haylen_caustics_source.zw), 0);
    float exponential = (log(max(moments.x, 1e-30)) / kHaylenMomentsExponent + 1.0) * 0.5;
    float mean = haylen_caustics_source.x > 1.5 ? exponential : moments.x + moments.z;
    float cascade = haylen_caustics_depths.x > 0.5 ? 1.0 - mean : mean;
    bool from_moments = haylen_caustics_source.x > 0.5;
    bool found = from_moments ? mean < 0.9999 : stored != haylen_caustics_depths.y;
    vec4 behind = haylen_caustics_world * vec4(place, from_moments ? cascade : stored, 1.0);
    float along = dot(behind.xyz / behind.w - world_position, l);
    float reach = from_moments && haylen_caustics_light.w > 0.0 ? mean / haylen_caustics_light.w - distance(haylen_caustics_light.xyz, world_position) : along;

    // The beam of the pixel across the light, straight and bent, at the depth of what lies behind the point.
    vec3 n = dot(normal, l) > 0.0 ? -normal : normal;
    vec3 bent = refract(l, n, 1.0 / max(ior, 1.0));
    vec3 drift = bent / max(dot(bent, l), 0.1) - l;
    vec3 across = dFdx(world_position);
    vec3 down = dFdy(world_position);
    float straight = abs(dot(cross(across, down), l));
    float spread = abs(dot(cross(across + reach * dFdx(drift), down + reach * dFdy(drift)), l));
    float focus = straight / max(spread, max(straight / kHaylenCausticsFocus, 1e-20));
    return reach > 0.0 && found ? focus : 1.0;
}
#endif
@end

@block haylen_view_lights3d
// The header of the lights of the view: the position of the camera and the exposure of the view, the count of the lights without a position, which come first, and of those with one, with 1 in its third number for a view of 8 bits, the row of the view matrix that gives the depth of a point along the camera and the row that gives its place to the right of the camera, the logarithmic depth of the view, 1 over its near distance, 1 over the base 2 logarithm of its far distance over its near one, and 1 when depth is reversed, the numbers that give the distance of a fragment from its position with logarithmic depth, the clusters of the lights with a position, the size of a tile in pixels, and their near distance, the scale of their slices and their far distance, and 1 in its first number when the effects of the view write the ambient occlusion into the occlusion image with the count of the decals of the view in its second, the environment of the view, its reflection intensity, the count of the mip levels of its reflection cube less 1 and 1 when it gives ambient light, the inverse of the rotation of its sky as a quaternion, and the nine spherical harmonics of the illuminance of its ambient light, times the ambient intensity and turned with its sky.
#ifndef HAYLEN_CASTER
layout(binding=3) uniform haylen_surface_lights {
    vec4 haylen_eye;
    vec4 haylen_light_counts;
    vec4 haylen_depth_row;
    vec4 haylen_side_row;
    vec4 haylen_log_depth_numbers;
    vec4 haylen_fragment_numbers;
    vec4 haylen_cluster_tiles;
    vec4 haylen_cluster_slices;
    vec4 haylen_screen_light;
    vec4 haylen_environment;
    vec4 haylen_environment_turn;
    vec4 haylen_irradiance[9];
};

// The position of the eye that sees the fragment, which the distances of the cascades of the sun are measured from: the camera of the view, or the eye of a pass of two views that draws it.
vec3 haylen_lights_eye() {
#ifdef HAYLEN_STEREO
    return haylen_draw_eye;
#else
    return haylen_eye.xyz;
#endif
}

// The light of a point as the image of the view keeps it: times the exposure of the view, brought into the gamut of sRGB with its hue kept for a view whose format holds no light below 0, such as a color of a texture of Display P3, and compressed as x / (1 + x) for a view of 8 bits, which its output expands, so light above white survives the bytes of its image. The stage pastes `haylen_gamut3d` of `haylen/3d/tone3d.glsl` before it.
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
// The depth of the opaque and masked surfaces of the view, which its G-buffer holds, one sample for each pixel, which a soft surface and the mask of outlines read through a sampler of their own and a transmissive surface through the sampler of single texels. The depth of a pass of two views is an array of a layer for each eye, which each fragment reads at the layer of its eye.
@sample_type haylen_view_depth depth
#ifdef HAYLEN_STEREO
layout(binding=14) uniform texture2DArray haylen_view_depth;
#define haylen_view_depth_texel(depth_sampler, pixel) texelFetch(sampler2DArray(haylen_view_depth, depth_sampler), ivec3(pixel, haylen_stereo_layer), 0).r
#else
layout(binding=14) uniform texture2D haylen_view_depth;
#define haylen_view_depth_texel(depth_sampler, pixel) texelFetch(sampler2D(haylen_view_depth, depth_sampler), pixel, 0).r
#endif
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

#ifdef HAYLEN_OUTLINE
// What a pick writes into its texel, one byte in each channel from the lowest: the number of the surface, or in the texel beside it the bits of the distance along the camera of the point that the texel sees.
vec4 haylen_pick_texel(float view_depth) {
    uint value = haylen_draw_outline.z > 1.5 ? floatBitsToUint(view_depth) : uint(haylen_draw_outline.x);
    return vec4((uvec4(value) >> uvec4(0u, 8u, 16u, 24u)) & uvec4(255u)) / 255.0;
}
#endif
@end
