// The surface contract of 3D, which a surface shader includes to draw in every pass of the 3D renderer: the depth prepass and the G-buffer of a view, its lit and unlit passes, its transparency and the shadow maps of its lights. A source includes this file and defines two blocks: `surface_vertex`, whose `void haylen_vertex(inout HaylenVertex v)` may move each vertex in the world, and `surface_fragment`, whose `void haylen_surface(HaylenFragment f, inout HaylenSurface s)` gives each point its color, alpha, normal and the metallic and roughness model of glTF, with the uniform blocks and textures of the material that each block reads. The library declares the program `surface3d` and the variants of every pass, which the renderer picks by the mesh, the material and the view, so a surface shader of an app or a plugin draws everywhere the surfaces of the engine draw. The renderer compiles it with `HAYLEN_UV` for a mesh with texture coordinates, `HAYLEN_COLOR` for the colors of the vertices, `HAYLEN_NORMAL` and `HAYLEN_TANGENT` for its normals and tangents, `HAYLEN_MASK` for a surface that draws only where its alpha reaches the cutoff of its material or the threshold of hashed alpha, `HAYLEN_LIT` for a surface that reflects the lights of its view, `HAYLEN_SHADOWS`, `HAYLEN_OCCLUSION` and `HAYLEN_TRANSMISSION` for a lit surface that reads the shadows, the light of the screen and the light behind it, `HAYLEN_PCSS` and `HAYLEN_MOMENTS` for a surface that reads shadows in a view whose lights soften them by the size of their source or filter them through the moments of their depth, `HAYLEN_LOG_DEPTH` for a view of logarithmic depth, `HAYLEN_GBUFFER` and `HAYLEN_MOTION` for the G-buffer and its motion, `HAYLEN_REVEAL` for the revealage of weighted transparency, which writes the alpha alone, `HAYLEN_CASTER` for the shadow maps, which write depth alone, or with `HAYLEN_MOMENTS` also the moments of their depth for the variance filters, `HAYLEN_SOFT` for a blended surface that fades where it meets the surfaces behind it, as soft particles do, which reads the depth of the G-buffer of its view, and `HAYLEN_SKIN` and `HAYLEN_MORPH` for a mesh that the joint palette and the morph weights of its instance deform, as `haylen/deform3d.glsl` deforms it in every pass before the vertex hook runs.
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
@include haylen/view3d.glsl
@include haylen/tone3d.glsl
@include haylen/alpha3d.glsl
@include haylen/sampling3d.glsl
@include haylen/lighting3d.glsl
@include haylen/deform3d.glsl
@vs haylen_surface3d_vs
// The block of the view: the matrix from the world to clip space, the row that gives the depth of a point along the camera, for logarithmic depth the two numbers that turn that depth into the depth of clip space, the matrix and the row of the frame before, the size of the view in pixels, the position of the camera with the time of the world in seconds, the right and up axes of the camera with the time of the world in the frame before, which a shadow map of a light takes from the view it draws for, so a surface that faces the camera casts the shadow of what the camera sees.
layout(binding=0) uniform haylen_surface_view {
    mat4 haylen_view_projection;
    vec4 haylen_view_depth_row;
    vec4 haylen_clip_depth;
    mat4 haylen_previous_view_projection;
    vec4 haylen_previous_depth_row;
    vec4 haylen_view_pixels;
    vec4 haylen_view_eye;
    vec4 haylen_view_right;
    vec4 haylen_view_up;
};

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

// The data of the instance, which the renderer keeps for every instance of a world, and for every member of a batch, in a vertex buffer that steps once for each instance: the rows of its world matrix, its tint in linear light, the rows of its world matrix in the frame before, and for a skinned or morphed mesh the texel of the directory of its palette and its weights in the deformation image of its world, which the copies of a batch share with their instance.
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
#ifdef HAYLEN_TRANSMISSION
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
    v.eye = haylen_view_eye.xyz;
    v.right = haylen_view_right.xyz;
    v.up = haylen_view_up.xyz;
    v.previous = previous;
    return v;
}

@include_block surface_vertex

void main() {
    mat4 model = haylen_rows_matrix(haylen_instance_row0, haylen_instance_row1, haylen_instance_row2);
    HaylenVertex v = haylen_make_vertex(model, haylen_view_eye.w, false);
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
    HaylenVertex before = haylen_make_vertex(previous_model, haylen_view_right.w, true);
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
#ifdef HAYLEN_TRANSMISSION
    // The thickness of a transmissive surface follows the scale of its instance, the mean of the lengths of its axes.
    haylen_model_scale = (length(model[0].xyz) + length(model[1].xyz) + length(model[2].xyz)) / 3.0;
#endif
}
@end

@fs haylen_surface3d_fs
// The block of the draw: the alpha cutoff of the material, the distance in meters over which a soft surface fades, how the surface draws its alpha, 0 with an alpha of 1, 1 premultiplied over what lies behind it, 2 as the share of the samples of each pixel that it covers, 3 against the threshold of hashed alpha and 4 premultiplied and weighed by its distance for weighted transparency, and the turn of the noise of hashed alpha, below 0 for noise that stays on the surface, then the position of the camera with the time of the world in seconds, and the four numbers that turn a depth of the depth image of the view into a distance along the camera, `(x * depth + y) / (z * depth + w)`.
layout(binding=2) uniform haylen_surface_draw {
    vec4 haylen_draw_settings;
    vec4 haylen_draw_eye;
    vec4 haylen_draw_depth;
};

#if defined(HAYLEN_CASTER) && defined(HAYLEN_MOMENTS)
// The light of the moments of a caster of a variance filter: the position of a spot or point light with 1 over its range, whose casters write their distance from it over its range, or 0 in its fourth number for a cascade of the sun, whose casters write their depth from 0 at its near plane to 1 at its far one, and 1 in the first number of the settings for the exponential variance filter and in the second when depth is reversed.
layout(binding=3) uniform haylen_surface_moments {
    vec4 haylen_moments_light;
    vec4 haylen_moments_settings;
};
#endif

#ifdef HAYLEN_SOFT
// The depth of the opaque and masked surfaces of the view, which its G-buffer holds, one sample for each pixel.
@sample_type haylen_view_depth depth
@sampler_type haylen_view_depth_sampler nonfiltering
layout(binding=14) uniform texture2D haylen_view_depth;
layout(binding=11) uniform sampler haylen_view_depth_sampler;
#endif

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
#ifdef HAYLEN_TRANSMISSION
flat in float haylen_model_scale;
#endif

#ifndef HAYLEN_CASTER
layout(location=0) out vec4 haylen_frag_color;
#ifdef HAYLEN_MOTION
layout(location=1) out vec4 haylen_frag_motion;
#endif
#elif defined(HAYLEN_MOMENTS)
layout(location=0) out vec4 haylen_frag_moments;
#endif

@include_block haylen_view3d
@include_block haylen_gamut3d
@include_block haylen_srgb3d
@include_block haylen_alpha3d
@include_block haylen_expand3d
@include_block haylen_sampling3d
@include_block haylen_lighting3d

// A point of the surface as the hook of a surface shader takes it: its position in the world, the normal of its mesh, or of its face for a mesh without normals, turned toward the side the camera sees, its tangent in the world, its texture coordinates, the color of its vertices, the two values of its own that the vertex hook wrote, the tint of its instance, the direction from it to the camera, its distance along the camera, its position in the space of its mesh where its alpha is masked, and the time of the world in seconds.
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
    float view_depth;
    vec3 object_position;
    float time;
};

// What a point of the surface shows: its base color in linear light and its alpha, its metallic share and roughness, its normal in the world, the share of the light from every side that reaches it, the light it gives off in linear light, the light that passes through it, as the options of a material describe them, and the share of its light that a blended surface adds to what lies behind it instead of covering it, as fire and sparks do. The tint of the instance multiplies the base color and the alpha after the hook.
struct HaylenSurface {
    vec3 base_color;
    float alpha;
    float metallic;
    float roughness;
    vec3 normal;
    float occlusion;
    vec3 emission;
    float transmission;
    float ior;
    float thickness;
    vec3 attenuation_color;
    float attenuation;
    float additive;
};

HaylenFragment haylen_fragment() {
    HaylenFragment f;
    f.world_position = haylen_world_position;
    f.view_direction = normalize(haylen_draw_eye.xyz - haylen_world_position);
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
    f.time = haylen_draw_eye.w;
    return f;
}

HaylenSurface haylen_default_surface(HaylenFragment f) {
    HaylenSurface s;
    s.base_color = vec3(1.0);
    s.alpha = 1.0;
    s.metallic = 0.0;
    s.roughness = 0.5;
    s.normal = f.face_normal;
    s.occlusion = 1.0;
    s.emission = vec3(0.0);
    s.transmission = 0.0;
    s.ior = 1.5;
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
#ifdef HAYLEN_SOFT
    // A soft surface fades over its distance to the surface behind it, measured along the camera, so its edge never cuts through the ground.
    float scene = texelFetch(sampler2D(haylen_view_depth, haylen_view_depth_sampler), ivec2(gl_FragCoord.xy), 0).r;
#ifdef HAYLEN_LOG_DEPTH
    float scene_distance = exp2((haylen_log_depth_numbers.z > 0.5 ? 1.0 - scene : scene) / haylen_log_depth_numbers.y) / haylen_log_depth_numbers.x;
#else
    float scene_distance = (haylen_draw_depth.x * scene + haylen_draw_depth.y) / (haylen_draw_depth.z * scene + haylen_draw_depth.w);
#endif
    s.alpha *= clamp((scene_distance - f.view_depth) / max(haylen_draw_settings.y, 1e-4), 0.0, 1.0);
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
#if defined(HAYLEN_GBUFFER)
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
    result.rgb += haylen_transmit_light(s.normal, f.view_direction, f.world_position, s.base_color, s.metallic, roughness, s.transmission, s.ior, s.thickness * haylen_model_scale, s.attenuation_color, s.attenuation);
#endif
#endif
    // Opaque surfaces and the points that a hashed surface draws hide what lies behind them.
    if (haylen_draw_settings.z < 0.5 || (haylen_draw_settings.z > 2.5 && haylen_draw_settings.z < 3.5)) {
        result.a = 1.0;
    }
    // A view whose format holds no light below 0 brings a color outside sRGB, such as one of a texture of Display P3, into its gamut with its hue kept, and a view of 8 bits keeps its light compressed as x / (1 + x), which its output expands, so light above white survives the bytes of its image.
    vec3 shown = result.rgb * haylen_eye.w;
    if (haylen_light_counts.w > 0.5) {
        shown = haylen_fit_gamut(shown, vec3(0.2126, 0.7152, 0.0722));
    }
    if (haylen_light_counts.z > 0.5) {
        shown = shown / (1.0 + shown);
    }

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
    float cascade_depth = haylen_moments_settings.y > 0.5 ? 1.0 - gl_FragCoord.z : gl_FragCoord.z;
    float depth = haylen_moments_light.w > 0.0 ? length(f.world_position - haylen_moments_light.xyz) * haylen_moments_light.w : cascade_depth;
    if (haylen_moments_settings.x > 0.5) {
        float warped = depth * 2.0 - 1.0;
        float positive = exp(kHaylenMomentsExponent * warped);
        float negative = -exp(-kHaylenMomentsExponent * warped);
        haylen_frag_moments = vec4(positive, positive * positive, negative, negative * negative);
    } else {
        // The square of the depth takes the spread of the depth over the pixel, which keeps a sloped surface from shadowing itself. Each moment keeps the half float nearest to it and what that half float misses, since the variance comes from the difference of two close moments, which one half float would lose, and the blur and the blend of the lookups add both parts alike.
        float across = dFdx(depth);
        float down = dFdy(depth);
        vec2 moments = vec2(depth, depth * depth + 0.25 * (across * across + down * down));
        vec2 nearest = unpackHalf2x16(packHalf2x16(moments));
        haylen_frag_moments = vec4(nearest, moments - nearest);
    }
#endif
}
@end

@program surface3d haylen_surface3d_vs haylen_surface3d_fs

// The variants of a surface shader that declares none of its own. Unlit surfaces take texture coordinates, vertex colors and a mask, lit ones also normals with or without tangents, shadows and the light of the screen, transmissive ones read the shadows and the light of the screen always, the G-buffer takes what the hook reads with the motion, the revealage of weighted transparency what its alpha reads, and the shadow maps what the alpha of a mask reads with the moments of the variance filters, and soft surfaces, which blend, take no mask. Lit surfaces that read shadows take the soft filters of their lights, and every variant compiles with and without a skin and morph targets.
@variants * [uv] [color] [mask] [logdepth] [skin] [morph]
@variants * (lit) [normal|normal tangent] [uv] [color] [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants * (lit) [normal|normal tangent] [uv] [color] (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth] [skin] [morph]
@variants * (gbuffer) [normal|normal tangent] [uv] [color] [mask] [motion] [logdepth] [skin] [morph]
@variants * (reveal) [normal|normal tangent] [uv] [color] [logdepth] [skin] [morph]
@variants * (caster) [uv] [color] [mask] [skin] [morph] [moments]
@variants * (lit) [normal|normal tangent] [uv] [color] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] (soft) [logdepth] [skin] [morph]
@variants * [uv] [color] (soft) [logdepth] [skin] [morph]
