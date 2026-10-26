// The raw shaders of 3D, which write their own vertex and fragment stages without the surface contract, for full control of what a mesh draws, such as a shape that a ray marches through, a hologram or a field of stars. A source includes this file, writes a vertex stage and a fragment stage with their own inputs, outputs, uniform blocks and textures, and pairs them into the program `raw3d`. The vertex stage pastes `haylen_raw3d_vertex`, which gives the block of the view, the data of the instance and the deformation of a skinned or morphed mesh, reads the attributes of the mesh it needs under their names, `position`, `normal`, `tangent`, `uv0` and `color`, and `barycentric` in a source that declares `barycentric` in its variants, and places each vertex with `haylen_raw_clip`. The fragment stage pastes `haylen_raw3d_fragment` and ends with `haylen_raw_write`, which draws its color as light of the view, unlit, in every pass the renderer draws it in: the passes of the view, the G-buffer and the depth prepass, the revealage of weighted transparency, the mask of outlines, the shadow maps of the lights and the depth of render targets. The renderer compiles it with `HAYLEN_MASK` for a material whose alpha is masked or hashed, `HAYLEN_LOG_DEPTH` for a view of logarithmic depth, `HAYLEN_SKIN` and `HAYLEN_MORPH` for a mesh that the joint palette and the morph weights of its instance deform, `HAYLEN_GBUFFER` with `HAYLEN_MOTION` for the G-buffer, `HAYLEN_REVEAL` for the revealage, `HAYLEN_OUTLINE` for the mask of outlines, `HAYLEN_CASTER` for the shadow maps, with `HAYLEN_DEPTH_MOMENTS` for the variance filters or `HAYLEN_TRANSMITTANCE` for a blended surface that lets light through, `HAYLEN_ADDITIVE` for a blended surface in a view whose camera clears only its depth, which covers the light that the view adds to what lies behind it, `HAYLEN_STEREO` for the views of two eyes that one pass of two views draws, where the block of the view gives each eye its own matrices, and `HAYLEN_FRAGMENT_DEPTH` for a source that declares `fragdepth` in its variants, whose fragment stage makes each pixel show a point of the world with `haylen_raw_depth`.
@feature gbuffer HAYLEN_GBUFFER
@feature caster HAYLEN_CASTER
@feature reveal HAYLEN_REVEAL
@feature mask HAYLEN_MASK
@feature depthmoments HAYLEN_DEPTH_MOMENTS
@feature motion HAYLEN_MOTION
@feature logdepth HAYLEN_LOG_DEPTH
@feature skin HAYLEN_SKIN
@feature morph HAYLEN_MORPH
@feature outline HAYLEN_OUTLINE
@feature transmittance HAYLEN_TRANSMITTANCE
@feature fragdepth HAYLEN_FRAGMENT_DEPTH
@feature additive HAYLEN_ADDITIVE
@feature stereo HAYLEN_STEREO
@feature barycentric HAYLEN_BARYCENTRIC
@include haylen/3d/draw3d.glsl
@include haylen/3d/view3d.glsl
@include haylen/3d/tone3d.glsl
@include haylen/3d/alpha3d.glsl
@include haylen/3d/deform3d.glsl

@block haylen_raw3d_vertex
@include_block haylen_view_block3d
@include_block haylen_instance3d
@include_block haylen_deform3d

#ifdef HAYLEN_MOTION
out vec4 haylen_raw_current_clip;
out vec4 haylen_raw_previous_clip;
out float haylen_raw_previous_depth;
flat out vec4 haylen_raw_motion_pixels;
#endif

// The world matrix of the instance that the vertex belongs to, which reads the data of the instance, so the stage calls it before `haylen_deform` of `haylen/3d/deform3d.glsl`, `haylen_raw_previous_model`, `haylen_raw_tint` and `haylen_raw_custom_data`.
mat4 haylen_raw_model() {
#ifdef HAYLEN_STORAGE_BUFFERS
    haylen_read_instance();
#endif
    return haylen_rows_matrix(haylen_instance_row0, haylen_instance_row1, haylen_instance_row2);
}

// The world matrix of the instance in the frame before, which the motion of the G-buffer reads, and the matrix of this frame where the pass reads no motion.
mat4 haylen_raw_previous_model() {
#ifdef HAYLEN_MOTION
    return haylen_rows_matrix(haylen_previous_row0, haylen_previous_row1, haylen_previous_row2);
#else
    return haylen_rows_matrix(haylen_instance_row0, haylen_instance_row1, haylen_instance_row2);
#endif
}

// The tint of the instance in linear light, which multiplies the color of the surfaces of the engine and which a raw shader takes where it wants it.
vec4 haylen_raw_tint() {
    return haylen_instance_tint;
}

// The custom data of the instance, four numbers that the app gives each instance, which a raw shader takes where it wants them.
vec4 haylen_raw_custom_data() {
    return haylen_instance_custom_data;
}

// The time of the world in seconds, and the position of the camera of the pass, or of the light of a shadow map.
float haylen_raw_time() {
    return haylen_view_time;
}

vec3 haylen_raw_eye() {
    return haylen_view_eye;
}

// The position in clip space of the pass of a point of the world, with the depth that logarithmic depth clips by, which the stage writes into `gl_Position`. The point where the vertex lay in the frame before gives the motion of the G-buffer, so a vertex that keeps its place in the world passes its point twice.
vec4 haylen_raw_clip(vec3 world_position, vec3 previous_world_position) {
    vec4 world = vec4(world_position, 1.0);
    vec4 clip = haylen_view_projection * world;
#ifdef HAYLEN_STEREO
    haylen_stereo_layer = int(gl_ViewIndex);
#endif
#ifdef HAYLEN_LOG_DEPTH
    clip.z = dot(haylen_view_depth_row, world) * haylen_clip_depth.x + haylen_clip_depth.y;
#endif
#ifdef HAYLEN_MOTION
    vec4 previous_world = vec4(previous_world_position, 1.0);
    haylen_raw_current_clip = haylen_view_projection * world;
    haylen_raw_previous_clip = haylen_previous_view_projection * previous_world;
    haylen_raw_previous_depth = dot(haylen_previous_depth_row, previous_world);
    haylen_raw_motion_pixels = haylen_view_pixels;
#endif
    return clip;
}
@end

@block haylen_raw3d_fragment
@include_block haylen_draw_block3d
@include_block haylen_view3d
@include_block haylen_gamut3d
@include_block haylen_view_lights3d
@include_block haylen_alpha3d

#ifdef HAYLEN_MOTION
in vec4 haylen_raw_current_clip;
in vec4 haylen_raw_previous_clip;
in float haylen_raw_previous_depth;
flat in vec4 haylen_raw_motion_pixels;
#endif

#ifndef HAYLEN_CASTER
layout(location=0) out vec4 haylen_frag_color;
#ifdef HAYLEN_MOTION
layout(location=1) out vec4 haylen_frag_motion;
#endif
#ifdef HAYLEN_ADDITIVE
layout(location=1) out vec4 haylen_frag_additive;
#endif
#elif defined(HAYLEN_DEPTH_MOMENTS)
layout(location=0) out vec4 haylen_frag_moments;
#elif defined(HAYLEN_TRANSMITTANCE)
layout(location=0) out vec4 haylen_frag_transmittance;
#endif

#ifdef HAYLEN_FRAGMENT_DEPTH
// The depth of the point that `haylen_raw_depth` makes the pixel show, which the fragment writes.
float haylen_raw_moved_depth = 0.0;
#endif

// The time of the world in seconds, and the position of the camera of the pass, or of the light of a shadow map.
float haylen_raw_time() {
    return haylen_draw_time;
}

vec3 haylen_raw_eye() {
    return haylen_draw_eye;
}

// The direction in which the pass sees a point of the world: from the camera of a view, the eye of a pass of two views or the light of a spot or point light, or along the parallel rays of the shadow map of the sun, which a shape that a ray marches through follows.
vec3 haylen_raw_ray(vec3 world_position) {
    return haylen_draw_ray_direction(world_position);
}

#ifdef HAYLEN_FRAGMENT_DEPTH
// Makes the pixel show a point of the world, as a shape that a ray marches through does, before `haylen_raw_write`, so it writes the depth of that point as the view or the light sees it and hides behind and in front of other surfaces at that depth.
void haylen_raw_depth(vec3 world_position) {
    vec4 point = vec4(world_position, 1.0);
    float w = dot(haylen_draw_clip_w, point);
#if defined(HAYLEN_LOG_DEPTH) && !defined(HAYLEN_CASTER)
    haylen_raw_moved_depth = haylen_log_depth(w, haylen_log_depth_numbers);
#else
    haylen_raw_moved_depth = dot(haylen_draw_clip_depth, point) / w;
#endif
}
#endif

// Draws the color of the fragment, its light in linear light and its alpha, at the point of the world it shows, with the normal of that point, which the G-buffer keeps, and its position in the space of its mesh, which the noise of hashed alpha stays on. A masked material draws only where the alpha reaches its cutoff, or the share of the samples it covers in a view with several, a hashed one where the alpha reaches the noise of the point, a blended one premultiplied over what lies behind it and an opaque one with an alpha of 1, in the light of the view. The G-buffer takes the normal with the roughness of a matte surface and the motion of the point, the revealage the alpha, the mask of outlines the share of the pixel that the surface covers in sight, and a shadow map the depth of the fragment, the moments of its depth for a variance filter, or the share of the light that a blended surface lets through for the transmittance map.
void haylen_raw_write(vec4 color, vec3 world_position, vec3 object_position, vec3 normal) {
    float alpha = color.a;
#ifdef HAYLEN_MASK
    bool cut = false;
    if (haylen_draw_settings.z > 2.5) {
        cut = alpha < haylen_hashed_alpha_threshold(object_position, gl_FragCoord.xy, haylen_draw_settings.w);
    } else if (haylen_draw_settings.z > 1.5) {
        alpha = clamp((alpha - haylen_draw_settings.x) / max(fwidth(alpha), 1e-4) + 0.5, 0.0, 1.0);
    } else {
        cut = alpha < haylen_draw_settings.x;
    }
    cut = haylen_fade_leaves_out(gl_FragCoord.xy, haylen_draw_receiver.z, haylen_draw_settings.w) || cut;
#endif

    // The depth of the fragment: the depth of the point that the pixel shows for a source that moves it, the depth of logarithmic depth from the distance of the fragment, or the depth that the GPU interpolated.
    float depth_written = gl_FragCoord.z;
#ifdef HAYLEN_FRAGMENT_DEPTH
    depth_written = haylen_raw_moved_depth;
    gl_FragDepth = depth_written;
#elif defined(HAYLEN_LOG_DEPTH) && !defined(HAYLEN_CASTER)
    depth_written = haylen_log_depth(haylen_fragment_distance(gl_FragCoord, haylen_fragment_numbers), haylen_log_depth_numbers);
    gl_FragDepth = depth_written;
#endif

    // The moments read the slope of the depth across the pixels, so every pixel takes them before the cut of its alpha.
#if defined(HAYLEN_CASTER) && defined(HAYLEN_DEPTH_MOMENTS)
    vec4 moments = haylen_caster_moments(world_position, depth_written);
#endif
#ifdef HAYLEN_MASK
    if (cut) {
        discard;
    }
#endif

#if defined(HAYLEN_OUTLINE)
    float own = haylen_scene_inverse_distance(depth_written, haylen_draw_depth);

    // A pick takes the surface that its texel sees where its alpha reaches the least alpha of the pick.
    if (haylen_draw_outline.z > 0.5) {
        if (alpha < haylen_draw_outline.y) {
            discard;
        }

        haylen_frag_color = haylen_pick_texel(1.0 / own);
        return;
    }

    // Every sample that the surface covers writes 1, 1 where no surface of the G-buffer lies in front of it and the style, as the surfaces of the engine write the mask of outlines.
    float scene = haylen_scene_inverse_distance(haylen_view_depth_texel(haylen_view_depth_sampler, ivec2(gl_FragCoord.xy)), haylen_draw_depth);
    float seen = scene * (1.0 - haylen_draw_outline.y) <= own ? 1.0 : 0.0;
    haylen_frag_color = vec4(1.0, seen, haylen_draw_outline.x, 1.0);
#elif defined(HAYLEN_GBUFFER)
    haylen_frag_color = vec4(haylen_fold_normal(normalize(normal)), 1.0, 1.0);
#ifdef HAYLEN_MOTION
    vec2 moved = (haylen_raw_current_clip.xy / haylen_raw_current_clip.w - haylen_raw_previous_clip.xy / haylen_raw_previous_clip.w) * vec2(0.5, -0.5);
    haylen_frag_motion = vec4(moved * haylen_raw_motion_pixels.xy, haylen_raw_previous_depth, 1.0);
#endif
#elif defined(HAYLEN_REVEAL)
    haylen_frag_color = vec4(alpha);
#elif !defined(HAYLEN_CASTER)
    // Opaque surfaces and the points that a hashed surface draws hide what lies behind them, and the samples that a masked surface covers take its color as it is.
    if (haylen_draw_settings.z < 0.5 || (haylen_draw_settings.z > 2.5 && haylen_draw_settings.z < 3.5)) {
        alpha = 1.0;
    }
    vec3 shown = haylen_view_light(color.rgb);
    haylen_frag_color = haylen_draw_settings.z > 1.5 && haylen_draw_settings.z < 2.5 ? vec4(shown, alpha) : vec4(shown * alpha, alpha);
#ifdef HAYLEN_ADDITIVE
    // A raw surface adds none of its light to what lies behind the view, so it only covers the light that the surfaces behind it add.
    haylen_frag_additive = vec4(0.0, 0.0, 0.0, haylen_frag_color.a);
#endif

    // A surface of weighted transparency weighs its light and its alpha by its distance in meters, as the surfaces of the engine do.
    if (haylen_draw_settings.z > 3.5) {
        float distance = 1.0 / max(haylen_scene_inverse_distance(depth_written, haylen_draw_depth), 1e-6);
        haylen_frag_color *= clamp(1.0 / (1e-5 + pow(distance / 5.0, 2.0) + pow(distance / 200.0, 6.0)), 1e-3, 300.0);
    }
#elif defined(HAYLEN_DEPTH_MOMENTS)
    haylen_frag_moments = moments;
#elif defined(HAYLEN_TRANSMITTANCE)
    // A blended caster lets through the share of the light that its alpha leaves uncovered, and the map keeps the depth of the nearest caster in its alpha.
    float coverage = haylen_draw_settings.z > 0.5 ? clamp(alpha, 0.0, 1.0) : 1.0;
    haylen_frag_transmittance = vec4(vec3(1.0 - coverage), depth_written);
#endif
}

// Draws the color of the fragment with the normal of the face of the triangle it lies on, turned toward the eye of the pass.
void haylen_raw_write(vec4 color, vec3 world_position, vec3 object_position) {
    vec3 face = normalize(cross(dFdx(world_position), dFdy(world_position)));
    if (dot(face, haylen_draw_eye - world_position) < 0.0) {
        face = -face;
    }
    haylen_raw_write(color, world_position, object_position, face);
}
@end

// The variants of a raw shader that declares none of its own, which take every pass that the renderer draws its surfaces in, with a mask, logarithmic depth, a skin and morph targets, and the blended surfaces of a view whose camera clears only its depth, which take no mask, with `additive`. The views of two eyes that a pass of two views draws at once take every variant of the views, `additive` ones among them, of the G-buffer of their depth prepass, of the revealage, of the mask of their outlines and of the casters of their planar shadows again with `stereo`.
@variants * [mask] [logdepth] [skin] [morph]
@variants * (gbuffer) [mask] [motion] [logdepth] [skin] [morph]
@variants * (reveal) [logdepth] [skin] [morph]
@variants * (outline) [mask] [logdepth] [skin] [morph]
@variants * (caster) [mask] [skin] [morph] [depthmoments]
@variants * (caster) (transmittance) [skin] [morph]
@variants * (additive) [logdepth] [skin] [morph]
@variants * (stereo) [mask] [logdepth] [skin] [morph]
@variants * (stereo) (gbuffer) [mask] [motion] [logdepth] [skin] [morph]
@variants * (stereo) (caster) [mask] [skin] [morph]
@variants * (stereo) (outline) [mask] [logdepth] [skin] [morph]
@variants * (stereo) (reveal) [logdepth] [skin] [morph]
@variants * (stereo) (additive) [logdepth] [skin] [morph]
