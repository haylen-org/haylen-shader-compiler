// The surface contract of 3D, which a surface shader includes to draw in every pass of the 3D renderer: the depth prepass and the G-buffer of a view, its lit and unlit passes, its transparency and the shadow maps of its lights. A source includes this file and defines two blocks: `surface_vertex`, whose `void haylen_vertex(inout HaylenVertex v)` may move each vertex in the world, and `surface_fragment`, whose `void haylen_surface(HaylenFragment f, inout HaylenSurface s)` gives each point its color, alpha, normal and the metallic and roughness model of glTF, with the uniform blocks and textures of the material that each block reads. The library declares the program `surface3d` and the variants of every pass, which the renderer picks by the mesh, the material and the view, so a surface shader of an app or a plugin draws everywhere the surfaces of the engine draw. The renderer compiles it with `HAYLEN_UV` for a mesh with texture coordinates, `HAYLEN_COLOR` for the colors of the vertices, `HAYLEN_NORMAL` and `HAYLEN_TANGENT` for its normals and tangents, `HAYLEN_MASK` for a surface that draws only where its alpha reaches the cutoff of its material or the threshold of hashed alpha, `HAYLEN_LIT` for a surface that reflects the lights of its view, `HAYLEN_SHADOWS`, `HAYLEN_OCCLUSION` and `HAYLEN_TRANSMISSION` for a lit surface that reads the shadows, the light of the screen and the light behind it, which also reads the depth of the G-buffer of its view, `HAYLEN_PCSS` and `HAYLEN_MOMENTS` for a surface that reads shadows in a view whose lights soften them by the size of their source or filter them through the moments of their depth, `HAYLEN_LOG_DEPTH` for a view of logarithmic depth, `HAYLEN_GBUFFER` and `HAYLEN_MOTION` for the G-buffer and its motion, `HAYLEN_REVEAL` for the revealage of weighted transparency, which writes the alpha alone, `HAYLEN_CASTER` for the shadow maps, which write depth alone, or with `HAYLEN_MOMENTS` also the moments of their depth for the variance filters, or with `HAYLEN_TRANSMITTANCE` the share of each color of the light that a transparent surface lets through and its depth, into the transmittance map of the shadows, `HAYLEN_SOFT` for a blended surface that fades where it meets the surfaces behind it, as soft particles do, which reads the depth of the G-buffer of its view, `HAYLEN_SKIN` and `HAYLEN_MORPH` for a mesh that the joint palette and the morph weights of its instance deform, as `haylen/deform3d.glsl` deforms it in every pass before the vertex hook runs, `HAYLEN_OUTLINE` for the mask of the outlines of a view, which writes how much of each pixel the surface covers, in sight or behind other surfaces, and its style, and `HAYLEN_FRAGMENT_DEPTH` for a source that declares `fragdepth` in its variants, whose hook moves the point that each pixel shows, as a shape that a ray marches through does, which every pass lights and writes the depth of.
@feature gbuffer HAYLEN_GBUFFER
@feature caster HAYLEN_CASTER
@feature reveal HAYLEN_REVEAL
@feature lit HAYLEN_LIT
@feature normal HAYLEN_NORMAL
@feature tangent HAYLEN_TANGENT
@feature uv HAYLEN_UV
@feature color HAYLEN_COLOR
@feature mask HAYLEN_MASK
@feature shadows HAYLEN_SHADOWS
@feature pcss HAYLEN_PCSS
@feature moments HAYLEN_MOMENTS
@feature occlusion HAYLEN_OCCLUSION
@feature transmission HAYLEN_TRANSMISSION
@feature motion HAYLEN_MOTION
@feature logdepth HAYLEN_LOG_DEPTH
@feature soft HAYLEN_SOFT
@feature skin HAYLEN_SKIN
@feature morph HAYLEN_MORPH
@feature outline HAYLEN_OUTLINE
@feature transmittance HAYLEN_TRANSMITTANCE
@feature fragdepth HAYLEN_FRAGMENT_DEPTH
@include haylen/draw3d.glsl
@include haylen/view3d.glsl
@include haylen/tone3d.glsl
@include haylen/alpha3d.glsl
@include haylen/sampling3d.glsl
@include haylen/lighting3d.glsl
@include haylen/deform3d.glsl
@vs haylen_surface3d_vs
@include_block haylen_view_block3d

in vec3 position;
#ifdef HAYLEN_NORMAL
in vec3 normal;
#endif
#ifdef HAYLEN_TANGENT
in vec4 tangent;
#endif
#ifdef HAYLEN_UV
in vec2 uv0;
#endif
#ifdef HAYLEN_COLOR
in vec4 color;
#endif

@include_block haylen_instance3d

out vec3 haylen_world_position;
#ifdef HAYLEN_NORMAL
out vec3 haylen_world_normal;
#endif
#ifdef HAYLEN_TANGENT
out vec4 haylen_world_tangent;
#endif
#ifdef HAYLEN_UV
out vec2 haylen_uv;
#endif
#ifdef HAYLEN_COLOR
out vec4 haylen_color;
#endif
out vec4 haylen_custom0;
out vec4 haylen_custom1;
out vec2 haylen_depths;
flat out vec4 haylen_tint;
#ifdef HAYLEN_MOTION
out vec4 haylen_current_clip;
out vec4 haylen_previous_clip;
flat out vec4 haylen_motion_pixels;
#endif
#ifdef HAYLEN_MASK
out vec3 haylen_object_position;
#endif
#if defined(HAYLEN_TRANSMISSION) || defined(HAYLEN_TRANSMITTANCE)
flat out float haylen_model_scale;
#endif

// A vertex of the mesh as the hook of a surface shader takes it: its position in the space of its mesh as the mesh was made, before its skin and morph targets move it, its position, normal and tangent in the world after them, which the hook may change, its texture coordinates and color, two values of its own that reach the fragment stage, the world matrix and the tint of its instance, the time of the world in seconds, the position and the axes of the camera, and whether the vertex is the one of the frame before, which the motion of the G-buffer moves through the hook too, so a surface that the hook moves shows its motion.
struct HaylenVertex {
    vec3 object_position;
    vec3 world_position;
    vec3 world_normal;
    vec4 world_tangent;
    vec2 uv;
    vec4 color;
    vec4 custom0;
    vec4 custom1;
    mat4 model;
    vec4 tint;
    float time;
    vec3 eye;
    vec3 right;
    vec3 up;
    bool previous;
};

@include_block haylen_deform3d

// The skin and the morph targets of the mesh move the vertex in the space of its mesh, by the palette and the weights of its instance in the frame of the vertex, before the world matrix places it.
HaylenVertex haylen_make_vertex(mat4 model, float time, bool previous) {
    vec3 mesh_position = position;
    vec3 mesh_normal = vec3(0.0);
    vec3 mesh_tangent = vec3(0.0);
#ifdef HAYLEN_NORMAL
    mesh_normal = normal;
#endif
#ifdef HAYLEN_TANGENT
    mesh_tangent = tangent.xyz;
#endif
    haylen_deform(previous, mesh_position, mesh_normal, mesh_tangent);

    HaylenVertex v;
    v.object_position = position;
    v.world_position = (model * vec4(mesh_position, 1.0)).xyz;
    v.world_normal = vec3(0.0);
    v.world_tangent = vec4(0.0);
#ifdef HAYLEN_NORMAL
    v.world_normal = normalize(haylen_normal_matrix(model) * mesh_normal);
#endif
#ifdef HAYLEN_TANGENT
    // A tangent lies in the surface, so it turns with the surface by the world matrix, and its handedness stays.
    v.world_tangent = vec4(normalize((model * vec4(mesh_tangent, 0.0)).xyz), tangent.w);
#endif
    v.uv = vec2(0.0);
#ifdef HAYLEN_UV
    v.uv = uv0;
#endif
    v.color = vec4(1.0);
#ifdef HAYLEN_COLOR
    v.color = color;
#endif
    v.custom0 = vec4(0.0);
    v.custom1 = vec4(0.0);
    v.model = model;
    v.tint = haylen_instance_tint;
    v.time = time;
    v.eye = haylen_view_eye;
    v.right = haylen_view_right;
    v.up = haylen_view_up.xyz;
    v.previous = previous;
    return v;
}

@include_block surface_vertex

void main() {
#ifdef HAYLEN_STORAGE_BUFFERS
    haylen_read_instance();
#endif
    mat4 model = haylen_rows_matrix(haylen_instance_row0, haylen_instance_row1, haylen_instance_row2);
    HaylenVertex v = haylen_make_vertex(model, haylen_view_time, false);
    haylen_vertex(v);
    vec4 world = vec4(v.world_position, 1.0);
    gl_Position = haylen_view_projection * world;

    // The depth along the camera is affine in the world, so it reaches each fragment exact. With logarithmic depth, the depth of clip space only clips, since the fragment stage writes the depth that the test reads.
    float view_depth = dot(haylen_view_depth_row, world);
#ifdef HAYLEN_LOG_DEPTH
    gl_Position.z = view_depth * haylen_clip_depth.x + haylen_clip_depth.y;
#endif
    haylen_world_position = v.world_position;
#ifdef HAYLEN_NORMAL
    haylen_world_normal = v.world_normal;
#endif
#ifdef HAYLEN_TANGENT
    haylen_world_tangent = v.world_tangent;
#endif
#ifdef HAYLEN_UV
    haylen_uv = v.uv;
#endif
#ifdef HAYLEN_COLOR
    haylen_color = v.color;
#endif
    haylen_custom0 = v.custom0;
    haylen_custom1 = v.custom1;
    haylen_depths = vec2(view_depth, 0.0);
    haylen_tint = v.tint;
#ifdef HAYLEN_MOTION
    // The point where the vertex lay in the frame before, through the world matrix of its instance, the time of the world and the matrices of the view in that frame, and its distance along the camera then.
    mat4 previous_model = haylen_rows_matrix(haylen_previous_row0, haylen_previous_row1, haylen_previous_row2);
    HaylenVertex before = haylen_make_vertex(previous_model, haylen_view_previous_time, true);
    haylen_vertex(before);
    vec4 previous_world = vec4(before.world_position, 1.0);
    haylen_current_clip = gl_Position;
    haylen_previous_clip = haylen_previous_view_projection * previous_world;
    haylen_depths.y = dot(haylen_previous_depth_row, previous_world);
    haylen_motion_pixels = haylen_view_pixels;
#endif
#ifdef HAYLEN_MASK
    haylen_object_position = position;
#endif
#if defined(HAYLEN_TRANSMISSION) || defined(HAYLEN_TRANSMITTANCE)
    // The thickness of a transmissive surface follows the scale of its instance, the mean of the lengths of its axes.
    haylen_model_scale = (length(model[0].xyz) + length(model[1].xyz) + length(model[2].xyz)) / 3.0;
#endif
}
@end

@fs haylen_surface3d_fs
@include_block haylen_draw_block3d

in vec3 haylen_world_position;
#ifdef HAYLEN_NORMAL
in vec3 haylen_world_normal;
#endif
#ifdef HAYLEN_TANGENT
in vec4 haylen_world_tangent;
#endif
#ifdef HAYLEN_UV
in vec2 haylen_uv;
#endif
#ifdef HAYLEN_COLOR
in vec4 haylen_color;
#endif
in vec4 haylen_custom0;
in vec4 haylen_custom1;
in vec2 haylen_depths;
flat in vec4 haylen_tint;
#ifdef HAYLEN_MOTION
in vec4 haylen_current_clip;
in vec4 haylen_previous_clip;
flat in vec4 haylen_motion_pixels;
#endif
#ifdef HAYLEN_MASK
in vec3 haylen_object_position;
#endif
#if defined(HAYLEN_TRANSMISSION) || defined(HAYLEN_TRANSMITTANCE)
flat in float haylen_model_scale;
#endif

#ifndef HAYLEN_CASTER
layout(location=0) out vec4 haylen_frag_color;
#ifdef HAYLEN_MOTION
layout(location=1) out vec4 haylen_frag_motion;
#endif
#elif defined(HAYLEN_MOMENTS)
layout(location=0) out vec4 haylen_frag_moments;
#elif defined(HAYLEN_TRANSMITTANCE)
layout(location=0) out vec4 haylen_frag_transmittance;
#endif

// The volumes that the light crosses behind a transmissive surface, which `refraction` of a surface takes: a thin wall, a sphere and a planar slab, as thick as its thickness, the values of `Material3D::Refraction`.
const int kHaylenRefractionThin = 0;
const int kHaylenRefractionSphere = 1;
const int kHaylenRefractionPlanar = 2;

@include_block haylen_view3d
@include_block haylen_gamut3d
@include_block haylen_view_lights3d
@include_block haylen_srgb3d
@include_block haylen_alpha3d
@include_block haylen_expand3d
@include_block haylen_sampling3d
@include_block haylen_lighting3d

// A point of the surface as the hook of a surface shader takes it: its position in the world, the normal of its mesh, or of its face for a mesh without normals, turned toward the side the camera sees, its tangent in the world, its texture coordinates, the color of its vertices, the two values of its own that the vertex hook wrote, the tint of its instance, the direction from it to the camera, the direction in which the pass sees it, from the camera of a view or from the light of a shadow map, along which a shape that a ray marches through lies, its distance along the camera, its position in the space of its mesh where its alpha is masked, and the time of the world in seconds.
struct HaylenFragment {
    vec3 world_position;
    vec3 face_normal;
    vec4 world_tangent;
    vec2 uv;
    vec4 color;
    vec4 custom0;
    vec4 custom1;
    vec4 tint;
    vec3 view_direction;
    vec3 ray_direction;
    float view_depth;
    vec3 object_position;
    float time;
};

// What a point of the surface shows: the point of the world it shows, which only a source that declares `fragdepth` moves, its base color in linear light and its alpha, its metallic share and roughness, its normal in the world, the share of the light from every side that reaches it, the light it gives off in linear light, the light that passes through it, as the options of a material describe them, and the share of its light that a blended surface adds to what lies behind it instead of covering it, as fire and sparks do. The tint of the instance multiplies the base color and the alpha after the hook.
struct HaylenSurface {
    vec3 position;
    vec3 base_color;
    float alpha;
    float metallic;
    float roughness;
    vec3 normal;
    float occlusion;
    vec3 emission;
    float transmission;
    float ior;
    int refraction;
    float thickness;
    vec3 attenuation_color;
    float attenuation;
    float additive;
};

HaylenFragment haylen_fragment() {
    HaylenFragment f;
    f.world_position = haylen_world_position;
    f.view_direction = normalize(haylen_draw_eye - haylen_world_position);
    f.ray_direction = haylen_draw_ray.w > 0.5 ? normalize(haylen_world_position - haylen_draw_ray.xyz) : haylen_draw_ray.xyz;
#ifdef HAYLEN_NORMAL
    // The back face of a surface drawn from both sides faces the other way.
    f.face_normal = normalize(haylen_world_normal);
    if (!gl_FrontFacing) {
        f.face_normal = -f.face_normal;
    }
#else
    // A mesh without normals takes the normal of each face, turned toward the eye, since the eye sees the side of a face that it draws.
    f.face_normal = normalize(cross(dFdx(haylen_world_position), dFdy(haylen_world_position)));
    if (dot(f.face_normal, f.view_direction) < 0.0) {
        f.face_normal = -f.face_normal;
    }
#endif
    f.world_tangent = vec4(0.0);
#ifdef HAYLEN_TANGENT
    f.world_tangent = haylen_world_tangent;
#endif
    f.uv = vec2(0.0);
#ifdef HAYLEN_UV
    f.uv = haylen_uv;
#endif
    f.color = vec4(1.0);
#ifdef HAYLEN_COLOR
    f.color = haylen_color;
#endif
    f.custom0 = haylen_custom0;
    f.custom1 = haylen_custom1;
    f.tint = haylen_tint;
    f.view_depth = haylen_depths.x;
    f.object_position = vec3(0.0);
#ifdef HAYLEN_MASK
    f.object_position = haylen_object_position;
#endif
    f.time = haylen_draw_time;
    return f;
}

HaylenSurface haylen_default_surface(HaylenFragment f) {
    HaylenSurface s;
    s.position = f.world_position;
    s.base_color = vec3(1.0);
    s.alpha = 1.0;
    s.metallic = 0.0;
    s.roughness = 0.5;
    s.normal = f.face_normal;
    s.occlusion = 1.0;
    s.emission = vec3(0.0);
    s.transmission = 0.0;
    s.ior = 1.5;
    s.refraction = kHaylenRefractionThin;
    s.thickness = 0.0;
    s.attenuation_color = vec3(1.0);
    s.attenuation = 0.0;
    s.additive = 0.0;
    return s;
}

// Takes a normal of a normal texture, from -1 to 1 in the space of the tangents of the surface, into the world, where its x runs along the first texture coordinate and its y against the second, up the image as glTF lays it out: along the tangents of the mesh, or along the directions of the texture coordinates on the screen, whose frame takes the sign of the side of the screen that each graphics API counts its rows from.
vec3 haylen_map_normal(HaylenFragment f, vec3 tangent_normal) {
    vec3 n = f.face_normal;
#ifdef HAYLEN_TANGENT
    vec3 t = normalize(f.world_tangent.xyz - n * dot(n, f.world_tangent.xyz));
    vec3 b = cross(n, t) * f.world_tangent.w;
#else
    vec3 dp1 = dFdx(f.world_position);
    vec3 dp2 = dFdy(f.world_position);
    vec2 duv1 = dFdx(f.uv);
    vec2 duv2 = dFdy(f.uv);
    vec3 dp2_across = cross(dp2, n);
    vec3 dp1_across = cross(n, dp1);
    float side = dot(n, cross(dp1, dp2)) < 0.0 ? -1.0 : 1.0;
    vec3 t = (dp2_across * duv1.x + dp1_across * duv2.x) * side;
    vec3 b = -(dp2_across * duv1.y + dp1_across * duv2.y) * side;
    float length_inverse = inversesqrt(max(max(dot(t, t), dot(b, b)), 1e-20));
    t *= length_inverse;
    b *= length_inverse;
#endif
    return normalize(t * tangent_normal.x + b * tangent_normal.y + n * tangent_normal.z);
}

@include_block surface_fragment

void main() {
#if defined(HAYLEN_LOG_DEPTH) && !defined(HAYLEN_CASTER)
    gl_FragDepth = haylen_log_depth(haylen_fragment_distance(gl_FragCoord, haylen_fragment_numbers), haylen_log_depth_numbers);
#endif
    HaylenFragment f = haylen_fragment();
    HaylenSurface s = haylen_default_surface(f);
    haylen_surface(f, s);
    s.base_color *= f.tint.rgb;
    s.alpha *= f.tint.a;
    float depth_written = gl_FragCoord.z;
#ifdef HAYLEN_FRAGMENT_DEPTH
    // A surface that moves the point it shows, as a shape that a ray marches through does, is lit at that point and writes its depth, as a view or a light sees it.
    vec4 surface_point = vec4(s.position, 1.0);
    float surface_w = dot(haylen_draw_clip_w, surface_point);
    f.world_position = s.position;
    f.view_direction = normalize(haylen_draw_eye - s.position);
#if defined(HAYLEN_LOG_DEPTH) && !defined(HAYLEN_CASTER)
    depth_written = haylen_log_depth(surface_w, haylen_log_depth_numbers);
#else
    depth_written = dot(haylen_draw_clip_depth, surface_point) / surface_w;
#endif
    gl_FragDepth = depth_written;
#ifndef HAYLEN_CASTER
    f.view_depth = 1.0 / haylen_scene_inverse_distance(depth_written, haylen_draw_depth);
#endif
#endif
#ifdef HAYLEN_SOFT
    // A soft surface fades over its distance to the surface behind it, measured along the camera, so its edge never cuts through the ground.
    float scene = haylen_scene_inverse_distance(texelFetch(sampler2D(haylen_view_depth, haylen_view_depth_sampler), ivec2(gl_FragCoord.xy), 0).r, haylen_draw_depth);
    float gap = scene > 0.0 ? 1.0 / scene - f.view_depth : haylen_draw_settings.y;
    s.alpha *= clamp(gap / max(haylen_draw_settings.y, 1e-4), 0.0, 1.0);
#endif
#ifdef HAYLEN_MASK
    // A hashed surface draws where its alpha reaches the noise of the point, and a masked one with several samples in each pixel turns its alpha into the share of the samples it covers, sharpened to a step one pixel wide at the cutoff, so the cut edge smooths without blurring the inside. With one sample, a masked surface draws only where its alpha reaches the cutoff.
    if (haylen_draw_settings.z > 2.5) {
        if (s.alpha < haylen_hashed_alpha_threshold(f.object_position, gl_FragCoord.xy, haylen_draw_settings.w)) {
            discard;
        }
    } else if (haylen_draw_settings.z > 1.5) {
        s.alpha = clamp((s.alpha - haylen_draw_settings.x) / max(fwidth(s.alpha), 1e-4) + 0.5, 0.0, 1.0);
    } else if (s.alpha < haylen_draw_settings.x) {
        discard;
    }
#endif
#if defined(HAYLEN_OUTLINE)
    // Every sample that the surface covers writes 1, 1 where no surface of the G-buffer lies in front of it and the style, so once the samples resolve, the mask holds the share of the pixel that outlined surfaces cover, the share of it in sight and the style times the first share.
    float scene = haylen_scene_inverse_distance(texelFetch(sampler2D(haylen_view_depth, haylen_view_depth_sampler), ivec2(gl_FragCoord.xy), 0).r, haylen_draw_depth);
    float seen = scene * f.view_depth * (1.0 - haylen_draw_outline.y) <= 1.0 ? 1.0 : 0.0;
    haylen_frag_color = vec4(1.0, seen, haylen_draw_outline.x, 1.0);
#elif defined(HAYLEN_GBUFFER)
    // The G-buffer keeps the normal and the roughness of the surface.
    haylen_frag_color = vec4(haylen_fold_normal(s.normal), s.roughness, 1.0);
#ifdef HAYLEN_MOTION
    // The pixels that the point of the surface moved by since the frame before, and its distance along the camera then. Both clip positions reach the fragment through the same interpolation, so a point that stays keeps no motion where a GPU snaps the corners of a triangle to its grid of subpixels, which moves the pixel of the fragment from the point.
    vec2 moved = (haylen_current_clip.xy / haylen_current_clip.w - haylen_previous_clip.xy / haylen_previous_clip.w) * vec2(0.5, -0.5);
    haylen_frag_motion = vec4(moved * haylen_motion_pixels.xy, haylen_depths.y, 1.0);
#endif
#elif defined(HAYLEN_REVEAL)
    // The revealage multiplies what it holds by 1 minus the alpha of the surface.
    haylen_frag_color = vec4(s.alpha);
#elif !defined(HAYLEN_CASTER)
    vec4 result = vec4(s.base_color, s.alpha);
#ifdef HAYLEN_LIT
#ifndef HAYLEN_TRANSMISSION
    // Only the transmissive pass draws the light behind a surface, so every other pass keeps the light that the surface scatters in full.
    s.transmission = 0.0;
#endif
    float roughness = haylen_filter_roughness(s.roughness, s.normal);
    result.rgb = haylen_light_surface(s.normal, f.view_direction, f.world_position, f.face_normal, s.base_color, s.metallic, roughness, s.occlusion, s.transmission, s.ior) + s.emission;
#ifdef HAYLEN_TRANSMISSION
    result.rgb += haylen_transmit_light(s.normal, f.view_direction, f.world_position, s.base_color, s.metallic, s.roughness, s.transmission, s.ior, s.refraction, s.thickness * haylen_model_scale, s.attenuation_color, s.attenuation, haylen_draw_depth);
#endif
#endif
    // Opaque surfaces and the points that a hashed surface draws hide what lies behind them.
    if (haylen_draw_settings.z < 0.5 || (haylen_draw_settings.z > 2.5 && haylen_draw_settings.z < 3.5)) {
        result.a = 1.0;
    }
    vec3 shown = haylen_view_light(result.rgb);

    // Blended surfaces draw premultiplied by their alpha, with the alpha that covers what lies behind them lowered by their additive share, the samples that a masked surface covers take its color as it is, and opaque surfaces keep an alpha of 1.
    haylen_frag_color = haylen_draw_settings.z > 1.5 && haylen_draw_settings.z < 2.5 ? vec4(shown, result.a) : vec4(shown * result.a, result.a);
    if (haylen_draw_settings.z > 0.5 && haylen_draw_settings.z < 1.5) {
        haylen_frag_color.a *= 1.0 - clamp(s.additive, 0.0, 1.0);
    }

    // A surface of weighted transparency weighs its light and its alpha by its distance in meters, so near surfaces count more than far ones where several cover a pixel, within bounds that keep the sums of half floats from overflowing.
    if (haylen_draw_settings.z > 3.5) {
        float distance = max(f.view_depth, 0.0);
        haylen_frag_color *= clamp(1.0 / (1e-5 + pow(distance / 5.0, 2.0) + pow(distance / 200.0, 6.0)), 1e-3, 300.0);
    }
#elif defined(HAYLEN_MOMENTS)
    haylen_frag_moments = haylen_caster_moments(f.world_position, depth_written);
#elif defined(HAYLEN_TRANSMITTANCE)
    // A transparent caster lets through the share of the light that its alpha leaves uncovered, with the additive share of its light, which covers nothing, and of the share it covers, which scatters the light as an opaque surface does, its transmission through the faces that its volume reflects a share of, tinted by its base color and absorbed along its thickness. The map multiplies the light of every caster that a texel sees and keeps the depth of the nearest one in its alpha.
    float coverage = haylen_draw_settings.z > 0.5 ? clamp(s.alpha * (1.0 - clamp(s.additive, 0.0, 1.0)), 0.0, 1.0) : 1.0;
    vec3 passed = vec3(0.0);
    if (s.transmission > 0.0) {
        float reflectance = (s.ior - 1.0) / (s.ior + 1.0);
        passed = s.base_color * (clamp(s.transmission, 0.0, 1.0) * (1.0 - s.metallic) * (1.0 - reflectance * reflectance));
        if (s.refraction != kHaylenRefractionThin && s.attenuation > 0.0) {
            passed *= pow(max(s.attenuation_color, vec3(1e-4)), vec3(s.thickness * haylen_model_scale * s.attenuation));
        }
    }
    haylen_frag_transmittance = vec4(vec3(1.0 - coverage) + coverage * passed, depth_written);
#endif
}
@end

@program surface3d haylen_surface3d_vs haylen_surface3d_fs

// The variants of a surface shader that declares none of its own. Unlit surfaces take texture coordinates, vertex colors and a mask, lit ones also normals with or without tangents, shadows and the light of the screen, transmissive ones read the shadows and the light of the screen always, the G-buffer takes what the hook reads with the motion, the revealage of weighted transparency what its alpha reads, and the shadow maps what the alpha of a mask reads with the moments of the variance filters, or what the color and alpha of a transparent surface read for the transmittance map, soft surfaces, which blend, take no mask, and the mask of outlines takes what the G-buffer takes but the motion. Lit surfaces that read shadows take the soft filters of their lights, and every variant compiles with and without a skin and morph targets.
@variants * [uv] [color] [mask] [logdepth] [skin] [morph]
@variants * (lit) [normal|normal tangent] [uv] [color] [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants * (lit) [normal|normal tangent] [uv] [color] (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth] [skin] [morph]
@variants * (gbuffer) [normal|normal tangent] [uv] [color] [mask] [motion] [logdepth] [skin] [morph]
@variants * (reveal) [normal|normal tangent] [uv] [color] [logdepth] [skin] [morph]
@variants * (caster) [uv] [color] [mask] [skin] [morph] [moments]
@variants * (caster) (transmittance) [uv] [color] [skin] [morph]
@variants * (lit) [normal|normal tangent] [uv] [color] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] (soft) [logdepth] [skin] [morph]
@variants * [uv] [color] (soft) [logdepth] [skin] [morph]
@variants * (outline) [normal|normal tangent] [uv] [color] [mask] [logdepth] [skin] [morph]
