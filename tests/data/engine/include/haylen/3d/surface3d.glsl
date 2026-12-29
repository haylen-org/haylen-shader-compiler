// The surface contract of 3D, which a surface shader includes to draw in every pass of the 3D renderer: the depth prepass and the G-buffer of a view, its lit and unlit passes, its transparency and the shadow maps of its lights. A source includes this file and defines two blocks: `surface_vertex`, whose `void haylen_vertex(inout HaylenVertex v)` may move each vertex in the world, and `surface_fragment`, whose `void haylen_surface(HaylenFragment f, inout HaylenSurface s)` gives each point its color, alpha, normal and the metallic and roughness model of glTF, with the uniform blocks and textures of the material that each block reads. The library declares the program `surface3d` and the variants of every pass, which the renderer picks by the mesh, the material and the view, so a surface shader of an app or a plugin draws everywhere the surfaces of the engine draw. The renderer compiles it with `HAYLEN_UV` for a mesh with texture coordinates, which also reads the second texture coordinates of the mesh, or the first ones of a mesh without them, as `HAYLEN_UV1`, `HAYLEN_COLOR` for the colors of the vertices, `HAYLEN_NORMAL` and `HAYLEN_TANGENT` for its normals and tangents, `HAYLEN_MASK` for a surface that draws only where its alpha reaches the cutoff of its material or the threshold of hashed alpha, `HAYLEN_LIT` for a surface that reflects the lights of its view, `HAYLEN_EXTENSIONS` for a surface whose material has extensions, whose layers, the specular layer, the clear coat, the sheen, the thin film, the stretched highlight, the diffuse light that passes from behind and the light that scatters under it, the lights of a lit surface reflect, and which reads the position and the normal of the mesh, `HAYLEN_SHADOWS`, `HAYLEN_OCCLUSION` and `HAYLEN_TRANSMISSION` for a lit surface that reads the shadows, the light of the screen and the light behind it, which also reads the depth of the G-buffer of its view, the constants `HAYLEN_PCSS` and `HAYLEN_MOMENTS` for a surface that reads shadows in a view whose lights soften them by the size of their source or filter them through the moments of their depth, `HAYLEN_LOG_DEPTH` for a view of logarithmic depth, `HAYLEN_GBUFFER` and `HAYLEN_MOTION` for the G-buffer and its motion, `HAYLEN_REVEAL` for the revealage of weighted transparency, which writes the alpha alone, `HAYLEN_CASTER` for the shadow maps, which write depth alone, or with `HAYLEN_DEPTH_MOMENTS` also the moments of their depth for the variance filters, or with `HAYLEN_TRANSMITTANCE` the share of each color of the light that a transparent surface lets through and its depth, into the transmittance map of the shadows, which `HAYLEN_CAUSTICS` brightens where a volume focuses that light on what lies behind it, by the depths of the shadow atlas, `HAYLEN_SOFT` for a blended surface that fades where it meets the surfaces behind it, as soft particles do, which reads the depth of the G-buffer of its view, `HAYLEN_SKIN` and `HAYLEN_MORPH` for a mesh that the joint palette and the morph weights of its instance deform, as `haylen/3d/deform3d.glsl` deforms it in every pass before the vertex hook runs, `HAYLEN_PRESKINNED` for the shadow maps of such a mesh on a device that bends its positions once in the frame in a compute program, which take those positions, `HAYLEN_OUTLINE` for the mask of the outlines of a view, which writes how much of each pixel the surface covers, in sight or behind other surfaces, and its style, `HAYLEN_COVERAGE` for a source that declares `coverage` in its variants, whose `float haylen_coverage(HaylenFragment f)` cuts away in every pass the points it gives less than one half, `HAYLEN_SHELLS` for a source that declares `shells` in its variants, whose material draws the surface in shells that the vertex hook moves apart by the `shell` of each vertex, `HAYLEN_BARYCENTRIC` for a source that declares `barycentric` in its variants, which reads the barycentric coordinates of the triangles of its mesh, as the lines of a wireframe do, `HAYLEN_LIGHTING` for a source that declares `lighting` in its lit variants, whose `vec3 haylen_light(HaylenFragment f, HaylenSurface s, HaylenLight light)` gives the light that the surface reflects from each direct light in place of the standard model, and `HAYLEN_FRAGMENT_DEPTH` for a source that declares `fragdepth` in its variants, whose hook moves the point that each pixel shows, as a shape that a ray marches through does, which every pass lights and writes the depth of.
@feature gbuffer HAYLEN_GBUFFER
@feature caster HAYLEN_CASTER
@feature reveal HAYLEN_REVEAL
@feature lit HAYLEN_LIT
@feature extensions HAYLEN_EXTENSIONS
@feature normal HAYLEN_NORMAL
@feature tangent HAYLEN_TANGENT
@feature uv HAYLEN_UV
@feature color HAYLEN_COLOR
@feature mask HAYLEN_MASK
@feature shadows HAYLEN_SHADOWS
@constant pcss HAYLEN_PCSS
@constant moments HAYLEN_MOMENTS
@feature depthmoments HAYLEN_DEPTH_MOMENTS
@feature occlusion HAYLEN_OCCLUSION
@feature transmission HAYLEN_TRANSMISSION
@feature motion HAYLEN_MOTION
@feature logdepth HAYLEN_LOG_DEPTH
@feature soft HAYLEN_SOFT
@feature skin HAYLEN_SKIN
@feature morph HAYLEN_MORPH
@feature preskinned HAYLEN_PRESKINNED
@feature outline HAYLEN_OUTLINE
@feature transmittance HAYLEN_TRANSMITTANCE
@feature caustics HAYLEN_CAUSTICS
@feature fragdepth HAYLEN_FRAGMENT_DEPTH
@feature additive HAYLEN_ADDITIVE
@feature stereo HAYLEN_STEREO
@feature lighting HAYLEN_LIGHTING
@feature coverage HAYLEN_COVERAGE
@feature shells HAYLEN_SHELLS
@feature barycentric HAYLEN_BARYCENTRIC
@attributes color tangent
@include haylen/3d/draw3d.glsl
@include haylen/3d/view3d.glsl
@include haylen/3d/tone3d.glsl
@include haylen/3d/alpha3d.glsl
@include haylen/3d/sampling3d.glsl
@include haylen/3d/lighting3d.glsl
@include haylen/3d/deform3d.glsl
@vs haylen_surface3d_vs
#ifdef HAYLEN_UV
#define HAYLEN_UV1
#endif
// The alpha of a masked or hashed material cuts its surface in the variants of `mask`, and in every variant of the passes that few surfaces draw in, the transmissive pass, the transmittance of the shadows and the revealage, whose sources so declare no mask.
#if defined(HAYLEN_MASK) || defined(HAYLEN_TRANSMISSION) || defined(HAYLEN_TRANSMITTANCE) || defined(HAYLEN_REVEAL)
#define HAYLEN_CUT
#endif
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
#ifdef HAYLEN_UV1
in vec2 uv1;
#endif
#ifdef HAYLEN_COLOR
in vec4 color;
#endif
#ifdef HAYLEN_BARYCENTRIC
in vec3 barycentric;
#endif

@include_block haylen_instance3d

// The position in the world with the distance along the camera, one vector, since WebGPU counts each value that reaches the fragment stage as a whole one.
out vec4 haylen_world_place;
#ifdef HAYLEN_NORMAL
out vec3 haylen_world_normal;
#endif
#ifdef HAYLEN_TANGENT
out vec4 haylen_world_tangent;
#endif
#ifdef HAYLEN_UV
out vec2 haylen_uv;
#endif
#ifdef HAYLEN_UV1
out vec2 haylen_uv1;
#endif
#ifdef HAYLEN_COLOR
out vec4 haylen_color;
#endif
#ifdef HAYLEN_BARYCENTRIC
out vec3 haylen_barycentric;
#endif
out vec4 haylen_custom0;
out vec4 haylen_custom1;
flat out vec4 haylen_tint;
#ifdef HAYLEN_GBUFFER
flat out float haylen_identity;
#endif
#ifdef HAYLEN_MOTION
out float haylen_previous_camera_depth;
out vec4 haylen_current_clip;
out vec4 haylen_previous_clip;
flat out vec4 haylen_motion_pixels;
#endif
#if defined(HAYLEN_CUT) || defined(HAYLEN_EXTENSIONS)
out vec3 haylen_object_position;
#endif
#if defined(HAYLEN_EXTENSIONS) && !defined(HAYLEN_LIT) && !defined(HAYLEN_DISPLAY)
out vec3 haylen_object_normal;
#endif
#if defined(HAYLEN_EXTENSIONS) && (defined(HAYLEN_LIT) || defined(HAYLEN_DISPLAY))
// The columns of the matrix that takes a normal of the space of the mesh into the world, with the scale of the instance in the fourth number of the first.
out vec4 haylen_normal_column0;
out vec3 haylen_normal_column1;
out vec3 haylen_normal_column2;
#elif defined(HAYLEN_TRANSMISSION) || defined(HAYLEN_TRANSMITTANCE)
flat out float haylen_model_scale;
#endif
#if defined(HAYLEN_STEREO) && defined(HAYLEN_LIT)
// The pixel of the image of the group camera where the vertex lands, before the division by its w, which a pass of two views reads the clusters of its lights by, as three numbers that fill the room beside the vectors, so the stages pass no more rows than WebGL2 guarantees.
out float haylen_stereo_cluster_x;
out float haylen_stereo_cluster_y;
out float haylen_stereo_cluster_w;
#endif

// A vertex of the mesh as the hook of a surface shader takes it: its position in the space of its mesh as the mesh was made, before its skin and morph targets move it, its position, normal and tangent in the world after them, which the hook may change, its two sets of texture coordinates and its color, its barycentric coordinates in a source whose variants take `barycentric`, and 1 in all three in every other one, two values of its own that reach the fragment stage, the world matrix, the matrix that takes a normal of the space of its mesh into the world, which reaches the fragment stage of a lit surface with extensions and which a hook that reads normals of a skinned mesh turns by `haylen_deform_turn`, the tint and the custom data of its instance, which reaches the fragment stage only through those two values, the time of the world in seconds, the position and the axes of the camera, and whether the vertex is the one of the frame before, which the motion of the G-buffer moves through the hook too, so a surface that the hook moves shows its motion, and the shell that the vertex belongs to in a source whose variants take `shells`, from 0 for the skin to 1 for the outermost, and 0 in every other one.
struct HaylenVertex {
    vec3 object_position;
    vec3 world_position;
    vec3 world_normal;
    vec4 world_tangent;
    vec2 uv;
    vec2 uv1;
    vec4 color;
    vec3 barycentric;
    vec4 custom0;
    vec4 custom1;
    mat4 model;
    mat3 normal_matrix;
    vec4 tint;
    vec4 custom_data;
    float time;
    vec3 eye;
    vec3 right;
    vec3 up;
    bool previous;
    float shell;
};

@include_block haylen_deform3d

// The scale of an instance, the mean of the lengths of the axes of its world matrix, which the lengths of a material in the space of the mesh follow, such as the thickness of a transmissive or scattering surface.
float haylen_instance_scale(mat4 model) {
    return (length(model[0].xyz) + length(model[1].xyz) + length(model[2].xyz)) / 3.0;
}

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
    // A tangent lies in the surface, so it turns with the surface by the world matrix, and a mirrored instance turns its handedness over.
    v.world_tangent = vec4(normalize((model * vec4(mesh_tangent, 0.0)).xyz), determinant(mat3(model)) < 0.0 ? -tangent.w : tangent.w);
#endif
    v.uv = vec2(0.0);
#ifdef HAYLEN_UV
    v.uv = uv0;
#endif
    v.uv1 = vec2(0.0);
#ifdef HAYLEN_UV1
    v.uv1 = uv1;
#endif
    v.color = vec4(1.0);
#ifdef HAYLEN_COLOR
    v.color = color;
#endif
    v.barycentric = vec3(1.0);
#ifdef HAYLEN_BARYCENTRIC
    v.barycentric = barycentric;
#endif
    v.custom0 = vec4(0.0);
    v.custom1 = vec4(0.0);
    v.model = model;
    v.normal_matrix = haylen_normal_matrix(model);
    v.tint = haylen_instance_tint;
    v.custom_data = haylen_instance_custom_data;
    v.time = time;
    v.eye = haylen_view_eye;
    v.right = haylen_view_right;
    v.up = haylen_view_up.xyz;
    v.previous = previous;
    v.shell = 0.0;
#ifdef HAYLEN_SHELLS
    v.shell = haylen_instance_shell;
#endif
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
    haylen_world_place = vec4(v.world_position, view_depth);
#ifdef HAYLEN_NORMAL
    haylen_world_normal = v.world_normal;
#endif
#ifdef HAYLEN_TANGENT
    haylen_world_tangent = v.world_tangent;
#endif
#ifdef HAYLEN_UV
    haylen_uv = v.uv;
#endif
#ifdef HAYLEN_UV1
    haylen_uv1 = v.uv1;
#endif
#ifdef HAYLEN_COLOR
    haylen_color = v.color;
#endif
#ifdef HAYLEN_BARYCENTRIC
    haylen_barycentric = v.barycentric;
#endif
    haylen_custom0 = v.custom0;
    haylen_custom1 = v.custom1;
    haylen_tint = v.tint;
#ifdef HAYLEN_STEREO
    haylen_stereo_layer = int(gl_ViewIndex);
#endif
#if defined(HAYLEN_STEREO) && defined(HAYLEN_LIT)
    // The pixel of the group camera is affine in clip space, so its parts reach each fragment exact and the fragment divides them there.
    vec4 group_clip = haylen_group_view_projection * world;
    haylen_stereo_cluster_x = (group_clip.x + group_clip.w) * 0.5 * haylen_view_pixels.x;
    haylen_stereo_cluster_y = (group_clip.w - group_clip.y) * 0.5 * haylen_view_pixels.y;
    haylen_stereo_cluster_w = group_clip.w;
#endif
#ifdef HAYLEN_MOTION
    // The point where the vertex lay in the frame before, through the world matrix of its instance, the time of the world and the matrices of the view in that frame, and its distance along the camera then.
    mat4 previous_model = haylen_rows_matrix(haylen_previous_row0, haylen_previous_row1, haylen_previous_row2);
    HaylenVertex before = haylen_make_vertex(previous_model, haylen_view_previous_time, true);
    haylen_vertex(before);
    vec4 previous_world = vec4(before.world_position, 1.0);
    haylen_current_clip = gl_Position;
    haylen_previous_clip = haylen_previous_view_projection * previous_world;
    haylen_previous_camera_depth = dot(haylen_previous_depth_row, previous_world);
    haylen_motion_pixels = haylen_view_pixels;
#endif
#ifdef HAYLEN_GBUFFER
    haylen_identity = haylen_instance_links.w;
#endif
#if defined(HAYLEN_CUT) || defined(HAYLEN_EXTENSIONS)
    haylen_object_position = position;
#endif
#if defined(HAYLEN_EXTENSIONS) && !defined(HAYLEN_LIT) && !defined(HAYLEN_DISPLAY)
    // The transpose of the world matrix takes a normal of the world back into the space of the mesh, whatever the scale of each axis, up to its length.
    haylen_object_normal = transpose(mat3(model)) * v.world_normal;
#endif
#if defined(HAYLEN_EXTENSIONS) && (defined(HAYLEN_LIT) || defined(HAYLEN_DISPLAY))
    // The normal matrix keeps a length near 1, so its numbers stay well inside the range of the fragment stage at any scale of the instance.
    float normal_length = max(max(length(v.normal_matrix[0]), length(v.normal_matrix[1])), max(length(v.normal_matrix[2]), 1e-30));
    haylen_normal_column0 = vec4(v.normal_matrix[0] / normal_length, haylen_instance_scale(model));
    haylen_normal_column1 = v.normal_matrix[1] / normal_length;
    haylen_normal_column2 = v.normal_matrix[2] / normal_length;
#elif defined(HAYLEN_TRANSMISSION) || defined(HAYLEN_TRANSMITTANCE)
    haylen_model_scale = haylen_instance_scale(model);
#endif
}
@end

@fs haylen_surface3d_fs
#ifdef HAYLEN_UV
#define HAYLEN_UV1
#endif
#if defined(HAYLEN_MASK) || defined(HAYLEN_TRANSMISSION) || defined(HAYLEN_TRANSMITTANCE) || defined(HAYLEN_REVEAL)
#define HAYLEN_CUT
#endif
@include_block haylen_draw_block3d

in vec4 haylen_world_place;
#ifdef HAYLEN_NORMAL
in vec3 haylen_world_normal;
#endif
#ifdef HAYLEN_TANGENT
in vec4 haylen_world_tangent;
#endif
#ifdef HAYLEN_UV
in vec2 haylen_uv;
#endif
#ifdef HAYLEN_UV1
in vec2 haylen_uv1;
#endif
#ifdef HAYLEN_COLOR
in vec4 haylen_color;
#endif
#ifdef HAYLEN_BARYCENTRIC
in vec3 haylen_barycentric;
#endif
in vec4 haylen_custom0;
in vec4 haylen_custom1;
flat in vec4 haylen_tint;
#ifdef HAYLEN_GBUFFER
flat in float haylen_identity;
#endif
#ifdef HAYLEN_MOTION
in float haylen_previous_camera_depth;
in vec4 haylen_current_clip;
in vec4 haylen_previous_clip;
flat in vec4 haylen_motion_pixels;
#endif
#if defined(HAYLEN_CUT) || defined(HAYLEN_EXTENSIONS)
in vec3 haylen_object_position;
#endif
#if defined(HAYLEN_EXTENSIONS) && !defined(HAYLEN_LIT) && !defined(HAYLEN_DISPLAY)
in vec3 haylen_object_normal;
#endif
#if defined(HAYLEN_EXTENSIONS) && (defined(HAYLEN_LIT) || defined(HAYLEN_DISPLAY))
in vec4 haylen_normal_column0;
in vec3 haylen_normal_column1;
in vec3 haylen_normal_column2;
#define haylen_model_scale haylen_normal_column0.w
#elif defined(HAYLEN_TRANSMISSION) || defined(HAYLEN_TRANSMITTANCE)
flat in float haylen_model_scale;
#endif
#if defined(HAYLEN_STEREO) && defined(HAYLEN_LIT)
in float haylen_stereo_cluster_x;
in float haylen_stereo_cluster_y;
in float haylen_stereo_cluster_w;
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

// The volumes that the light crosses behind a transmissive surface, which `refraction` of a surface takes: a thin wall, a sphere and a planar slab, as thick as its thickness, the values of `Material3D::Refraction`.
const int kHaylenRefractionThin = 0;
const int kHaylenRefractionSphere = 1;
const int kHaylenRefractionPlanar = 2;

// The shading models of a lit surface, which `shading` of a surface takes in a variant with `extensions`: the metallic and roughness model of glTF, the flat bands of light and the hard highlight of a toon surface, the two shifted highlights of hair along the direction of the stretch of the surface, and a surface that shows only the shadows that fall on it, as its base color with an alpha that grows with the light they hold back. A variant with `HAYLEN_SIMPLE` takes the cheap models of Lambert, a matte surface, and of Blinn and Phong, with a highlight.
const int kHaylenShadingStandard = 0;
const int kHaylenShadingToon = 1;
const int kHaylenShadingHair = 2;
const int kHaylenShadingShadowOnly = 3;
const int kHaylenShadingLambert = 4;
const int kHaylenShadingBlinnPhong = 5;

@include_block haylen_view3d
@include_block haylen_gamut3d
@include_block haylen_view_lights3d
@include_block haylen_srgb
@include_block haylen_alpha3d
@include_block haylen_expand3d
@include_block haylen_sampling3d
@include_block haylen_lighting3d

// A point of the surface as the hook of a surface shader takes it: its position in the world, the normal of its mesh, or of its face for a mesh without normals, turned toward the side the camera sees, its tangent in the world, its two sets of texture coordinates, the color of its vertices, its place in its triangle by the barycentric coordinates that the mesh keeps, which fall to 0 on each edge that shows, in a source whose variants take `barycentric`, the two values of its own that the vertex hook wrote, the tint of its instance, the direction from it to the camera, the direction in which the pass sees it, from the camera of a view or from the light of a shadow map, along which a shape that a ray marches through lies, its distance along the camera, its position in the space of its mesh where its alpha is masked or its material has extensions, its normal in the space of its mesh where its material has extensions, the matrix that takes a normal of the space of its mesh into the world, up to its length, and the scale of its instance where a lit material has extensions, and the time of the world in seconds.
struct HaylenFragment {
    vec3 world_position;
    vec3 face_normal;
    vec4 world_tangent;
    vec2 uv;
    vec2 uv1;
    vec4 color;
    vec3 barycentric;
    vec4 custom0;
    vec4 custom1;
    vec4 tint;
    vec3 view_direction;
    vec3 ray_direction;
    float view_depth;
    vec3 object_position;
    vec3 object_normal;
    mat3 normal_matrix;
    float instance_scale;
    float time;
};

// What a point of the surface shows: the point of the world it shows, which only a source that declares `fragdepth` moves, its base color in linear light and its alpha, its metallic share and roughness, its normal in the world, the share of the light from every side that reaches it, the light it gives off in linear light, the light that passes through it with the spread of its colors, the layers over its model that `HaylenLayers` of `haylen/3d/lighting3d.glsl` describes, which a variant without `extensions` leaves unlit, as the options of a material describe them, the shading model of `kHaylenShadingStandard`, `kHaylenShadingToon`, `kHaylenShadingHair` or `kHaylenShadingShadowOnly`, which only a variant with `extensions` lights, with the number of bands of a toon surface and the share of a band that its edges soften over, how far the highlights of hair shift along the normal, the light from every side that a light map baked for it in linear light with the share of the light of the sky that it takes the place of, and the share of its light that a blended surface adds to what lies behind it instead of covering it, as fire and sparks do. The tint of the instance multiplies the base color and the alpha after the hook.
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
    float dispersion;
    float specular;
    vec3 specular_color;
    float clearcoat;
    float clearcoat_roughness;
    vec3 clearcoat_normal;
    vec3 sheen_color;
    float sheen_roughness;
    float iridescence;
    float iridescence_ior;
    float iridescence_thickness;
    float anisotropy;
    vec3 anisotropy_direction;
    float diffuse_transmission;
    vec3 diffuse_transmission_color;
    float transmission_scatter;
    vec3 transmission_scatter_color;
    float transmission_scatter_anisotropy;
    float subsurface;
    vec3 subsurface_color;
    vec3 subsurface_radius;
    float subsurface_anisotropy;
    vec4 baked_light;
    int shading;
    float toon_bands;
    float toon_softness;
    float hair_shift;
    float retroreflection;
    float additive;
};

// One light that reaches a point of the surface, as the `haylen_light` hook of a surface shader takes it: the direction from the point toward the light, its color in linear light, and the share of it that its distance, its cone and the shadows of its light leave, tinted by the surfaces that let light through.
struct HaylenLight {
    vec3 direction;
    vec3 color;
    vec3 attenuation;
};

HaylenFragment haylen_fragment() {
    HaylenFragment f;
    f.world_position = haylen_world_place.xyz;
    f.view_direction = normalize(haylen_draw_eye - f.world_position);
    f.ray_direction = haylen_draw_ray_direction(f.world_position);
#ifdef HAYLEN_NORMAL
    // The back face of a surface drawn from both sides faces the other way.
    f.face_normal = normalize(haylen_world_normal);
    if (!gl_FrontFacing) {
        f.face_normal = -f.face_normal;
    }
#else
    // A mesh without normals takes the normal of each face, turned toward the eye, since the eye sees the side of a face that it draws.
    f.face_normal = normalize(cross(dFdx(f.world_position), dFdy(f.world_position)));
    if (dot(f.face_normal, f.view_direction) < 0.0) {
        f.face_normal = -f.face_normal;
    }
#endif
    // A surface of flat shading shows each face with the normal of its plane, turned toward the eye, whatever normals its mesh holds.
    if (haylen_draw_material.y > 0.5) {
        vec3 plane = normalize(cross(dFdx(f.world_position), dFdy(f.world_position)));
        f.face_normal = dot(plane, f.view_direction) < 0.0 ? -plane : plane;
    }
    f.world_tangent = vec4(0.0);
#ifdef HAYLEN_TANGENT
    f.world_tangent = haylen_world_tangent;
#endif
    f.uv = vec2(0.0);
#ifdef HAYLEN_UV
    f.uv = haylen_uv;
#endif
    f.uv1 = vec2(0.0);
#ifdef HAYLEN_UV1
    f.uv1 = haylen_uv1;
#endif
    f.color = vec4(1.0);
#ifdef HAYLEN_COLOR
    f.color = haylen_color;
#endif
    f.barycentric = vec3(1.0);
#ifdef HAYLEN_BARYCENTRIC
    f.barycentric = haylen_barycentric;
#endif
    f.custom0 = haylen_custom0;
    f.custom1 = haylen_custom1;
    f.tint = haylen_tint;
    f.view_depth = haylen_world_place.w;
    f.object_position = vec3(0.0);
    f.object_normal = vec3(0.0);
#if defined(HAYLEN_CUT) || defined(HAYLEN_EXTENSIONS)
    f.object_position = haylen_object_position;
#endif
    f.normal_matrix = mat3(1.0);
    f.instance_scale = 1.0;
#if defined(HAYLEN_EXTENSIONS) && (defined(HAYLEN_LIT) || defined(HAYLEN_DISPLAY))
    vec3 first_column = haylen_normal_column0.xyz;
    f.normal_matrix = mat3(first_column, haylen_normal_column1, haylen_normal_column2);
    f.instance_scale = haylen_model_scale;
#ifdef HAYLEN_NORMAL
    // The inverse of the normal matrix takes the normal of the mesh back into its space, up to its length, so no value of its own carries it from the vertex stage.
    vec3 cofactor = cross(haylen_normal_column1, haylen_normal_column2);
    f.object_normal = vec3(dot(cofactor, haylen_world_normal), dot(cross(haylen_normal_column2, first_column), haylen_world_normal), dot(cross(first_column, haylen_normal_column1), haylen_world_normal)) * (dot(first_column, cofactor) < 0.0 ? -1.0 : 1.0);
#endif
#elif defined(HAYLEN_EXTENSIONS)
    f.object_normal = haylen_object_normal;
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
    s.dispersion = 0.0;
    s.specular = 1.0;
    s.specular_color = vec3(1.0);
    s.clearcoat = 0.0;
    s.clearcoat_roughness = 0.0;
    s.clearcoat_normal = f.face_normal;
    s.sheen_color = vec3(0.0);
    s.sheen_roughness = 0.0;
    s.iridescence = 0.0;
    s.iridescence_ior = 1.3;
    s.iridescence_thickness = 400.0;
    s.anisotropy = 0.0;
    s.anisotropy_direction = vec3(0.0);
    s.diffuse_transmission = 0.0;
    s.diffuse_transmission_color = vec3(1.0);
    s.transmission_scatter = 0.0;
    s.transmission_scatter_color = vec3(1.0);
    s.transmission_scatter_anisotropy = 0.0;
    s.subsurface = 0.0;
    s.subsurface_color = vec3(1.0);
    s.subsurface_radius = vec3(0.01, 0.005, 0.0025);
    s.subsurface_anisotropy = 0.0;
    s.baked_light = vec4(0.0);
    s.shading = kHaylenShadingStandard;
    s.toon_bands = 3.0;
    s.toon_softness = 0.05;
    s.hair_shift = 0.1;
    s.retroreflection = 0.0;
    s.additive = 0.0;
    return s;
}

// The frame around a normal in the world along any two coordinates that run over the surface, such as texture coordinates or the coordinates of a projection on a plane: the direction of the first coordinate, the direction up the second, as glTF lays an image out, and the normal, found from how the coordinates and the position change across the pixels of the screen.
mat3 haylen_coordinate_frame(HaylenFragment f, vec3 n, vec2 coordinates) {
    vec3 dp1 = dFdx(f.world_position);
    vec3 dp2 = dFdy(f.world_position);
    vec2 duv1 = dFdx(coordinates);
    vec2 duv2 = dFdy(coordinates);
    vec3 dp2_across = cross(dp2, n);
    vec3 dp1_across = cross(n, dp1);
    float side = dot(n, cross(dp1, dp2)) < 0.0 ? -1.0 : 1.0;
    vec3 t = (dp2_across * duv1.x + dp1_across * duv2.x) * side;
    vec3 b = -(dp2_across * duv1.y + dp1_across * duv2.y) * side;
    float length_inverse = inversesqrt(max(max(dot(t, t), dot(b, b)), 1e-20));
    return mat3(t * length_inverse, b * length_inverse, n);
}

// The frame of the tangents of the surface around a normal in the world: the direction of the first texture coordinate, the direction up the second, as glTF lays an image out, and the normal, along the tangents of the mesh, or along the directions of the texture coordinates on the screen, whose frame takes the sign of the side of the screen that each graphics API counts its rows from.
mat3 haylen_tangent_frame(HaylenFragment f, vec3 n) {
#ifdef HAYLEN_TANGENT
    vec3 t = normalize(f.world_tangent.xyz - n * dot(n, f.world_tangent.xyz));
    vec3 b = cross(n, t) * f.world_tangent.w;
    return mat3(t, b, n);
#else
    return haylen_coordinate_frame(f, n, f.uv);
#endif
}

// Takes a normal of a normal texture, from -1 to 1 in the space of the tangents of the surface, where its x runs along the first texture coordinate and its y against the second, into the world.
vec3 haylen_map_normal(HaylenFragment f, vec3 tangent_normal) {
    return normalize(haylen_tangent_frame(f, f.face_normal) * tangent_normal);
}

#if defined(HAYLEN_EXTENSIONS) && (defined(HAYLEN_LIT) || defined(HAYLEN_DISPLAY))
// Takes a normal of the space of the mesh, as a normal texture baked in object space holds it, from -1 to 1 along the axes of the mesh, into the world, turned with the face toward the side the camera sees.
vec3 haylen_object_map_normal(HaylenFragment f, vec3 object_normal) {
    vec3 turned = normalize(f.normal_matrix * object_normal);
    return gl_FrontFacing ? turned : -turned;
}
#endif

// Tilts a normal of the world along the slope of a height over the surface, from how far the height in meters changes across one pixel to the right and one down, so a height map gives its bumps without tangents.
vec3 haylen_bump_normal(HaylenFragment f, vec3 normal, vec2 rise) {
    vec3 across = dFdx(f.world_position);
    vec3 down = dFdy(f.world_position);
    vec3 first = cross(down, normal);
    vec3 second = cross(normal, across);
    float area = dot(across, first);
    vec3 tilted = abs(area) * normal - (area < 0.0 ? -1.0 : 1.0) * (rise.x * first + rise.y * second);
    float tilted_length = length(tilted);
    return tilted_length > 0.0 ? tilted / tilted_length : normal;
}

#if defined(HAYLEN_SOFT) || defined(HAYLEN_TRANSMISSION)
// The distance in meters along the camera of the opaque surface behind the pixel, which the depth of the G-buffer of the view holds, or -1 where nothing but the sky lies behind it.
float haylen_scene_distance() {
#ifdef HAYLEN_SOFT
    float depth = haylen_view_depth_texel(haylen_view_depth_sampler, ivec2(gl_FragCoord.xy));
#else
    float depth = haylen_view_depth_texel(haylen_nearest_sampler, ivec2(gl_FragCoord.xy));
#endif
    float scene = haylen_scene_inverse_distance(depth, haylen_draw_depth);
    return scene > 0.0 ? 1.0 / scene : -1.0;
}
#endif

#ifdef HAYLEN_SOFT
// The normals of the opaque surfaces of the view, which its G-buffer holds folded onto an octahedron, one sample for each pixel.
#ifdef HAYLEN_STEREO
layout(binding=9) uniform texture2DArray haylen_view_normals;
#define haylen_view_normals_texel(pixel) texelFetch(sampler2DArray(haylen_view_normals, haylen_view_depth_sampler), ivec3(pixel, haylen_stereo_layer), 0)
#else
layout(binding=9) uniform texture2D haylen_view_normals;
#define haylen_view_normals_texel(pixel) texelFetch(sampler2D(haylen_view_normals, haylen_view_depth_sampler), pixel, 0)
#endif

// The normal in the world of the opaque surface behind the pixel, as the G-buffer of the view keeps it.
vec3 haylen_scene_normal() {
    return haylen_unfold_normal(haylen_view_normals_texel(ivec2(gl_FragCoord.xy)).rg);
}
#endif

#ifdef HAYLEN_TRANSMISSION
// The light of the view behind the surface at a place from 0 at the top-left corner of the view to 1 at the bottom-right one, in linear light as the surface gives off its emission, or the light of the sky where nothing but the sky lies there.
vec3 haylen_scene_color(vec2 place) {
    return haylen_transmission_light(vec3(place, 1.0), vec3(0.0, 0.0, -1.0), 0.0);
}

// The place of the pixel on the view, from 0 at the top-left corner to 1 at the bottom-right one, which `haylen_scene_color` reads.
vec2 haylen_scene_place() {
    return gl_FragCoord.xy / haylen_transmission_pixels.xy;
}
#endif

@include_block surface_fragment

#if defined(HAYLEN_LAYERS) && !defined(HAYLEN_TOON_RAMP)
vec3 haylen_toon_ramp(float n_dot_l, float bands, float softness) {
    return haylen_toon_steps(n_dot_l, bands, softness);
}
#endif

#ifdef HAYLEN_LIGHTING
// The point and the surface that the lights of the pixel reach, which the `haylen_light` hook of the source takes with each light.
HaylenFragment haylen_lighting_fragment;
HaylenSurface haylen_lighting_surface;

vec3 haylen_surface_light(vec3 direction, vec3 color, vec3 attenuation) {
    return haylen_light(haylen_lighting_fragment, haylen_lighting_surface, HaylenLight(direction, color, attenuation));
}
#endif

void main() {
#if defined(HAYLEN_LOG_DEPTH) && !defined(HAYLEN_CASTER)
    gl_FragDepth = haylen_log_depth(haylen_fragment_distance(gl_FragCoord, haylen_fragment_numbers), haylen_log_depth_numbers);
#endif
    HaylenFragment f = haylen_fragment();
#ifdef HAYLEN_COVERAGE
    // A point that the coverage hook cuts away draws in no pass, so the cut holds in the shadows, the depth and the G-buffer of every material.
    bool cut = haylen_coverage(f) < 0.5;
#elif defined(HAYLEN_CUT)
    bool cut = false;
#endif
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
    float scene = haylen_scene_distance();
    float gap = scene > 0.0 ? scene - f.view_depth : haylen_draw_settings.y;
    s.alpha *= clamp(gap / max(haylen_draw_settings.y, 1e-4), 0.0, 1.0);
#endif
#ifdef HAYLEN_CUT
    // A hashed surface draws where its alpha reaches the noise of the point, and a masked one with several samples in each pixel turns its alpha into the share of the samples it covers, sharpened to a step one pixel wide at the cutoff, so the cut edge smooths without blurring the inside. With one sample, a masked surface draws only where its alpha reaches the cutoff, which is 0 for the materials that their alpha cuts nowhere.
    if (haylen_draw_settings.z > 2.5) {
        cut = s.alpha < haylen_hashed_alpha_threshold(f.object_position, gl_FragCoord.xy, haylen_draw_settings.w) || cut;
    } else if (haylen_draw_settings.z > 1.5) {
        s.alpha = clamp((s.alpha - haylen_draw_settings.x) / max(fwidth(s.alpha), 1e-4) + 0.5, 0.0, 1.0);
    } else {
        cut = s.alpha < haylen_draw_settings.x || cut;
    }
    cut = haylen_fade_leaves_out(gl_FragCoord.xy, haylen_draw_receiver.z, haylen_draw_settings.w) || cut;
#endif

    // What reads the slopes of the surface across the pixels runs before the cut, since a pixel that is cut away gives the pixels beside it no slopes: the decals with the mip levels of their textures, the turn of the normals that widens the highlights, the curve of the mesh, the mip level of the light behind a transmissive surface, the spread of the depth in the moments of the shadows and the focus of the caustics.
#ifdef HAYLEN_CAUSTICS
    float focus = haylen_caustics_focus(f.world_position, s.normal, s.ior);
#endif
#if defined(HAYLEN_CASTER) && defined(HAYLEN_DEPTH_MOMENTS)
    vec4 moments = haylen_caster_moments(f.world_position, depth_written);
#endif
#ifdef HAYLEN_LIT
#ifdef HAYLEN_TRANSMISSION
    // The scatter of the transmission takes its share of the light that passes straight, which the lobes of the surface scatter instead.
    float straight = s.transmission * (1.0 - s.transmission_scatter);
    vec3 through = haylen_transmit_light(s.normal, f.view_direction, f.world_position, s.base_color, s.metallic, s.roughness, straight, s.ior, s.dispersion, s.refraction, s.thickness * haylen_model_scale, s.attenuation_color, s.attenuation, haylen_draw_depth);
#else
    // Only the transmissive pass draws the light behind a surface, so every other pass keeps the light that the surface scatters in full.
    s.transmission = 0.0;

    // The decals of the world lie on the surface before its light, so they take the light and the shadows of the surface.
    HaylenDecalSurface decals = HaylenDecalSurface(s.base_color, s.metallic, s.roughness, s.normal, s.occlusion, s.emission);
    haylen_apply_decals(f.world_position, dFdx(f.world_position), dFdy(f.world_position), f.face_normal, decals);
    s.base_color = decals.base_color;
    s.metallic = decals.metallic;
    s.roughness = decals.roughness;
    s.normal = decals.normal;
    s.occlusion = decals.occlusion;
    s.emission = decals.emission;
#endif
    float roughness = haylen_filter_roughness(s.roughness, s.normal);
    float coat_roughness = haylen_filter_roughness(s.clearcoat_roughness, s.clearcoat_normal);
    float curvature = 0.0;
    float thickness = 0.0;
#ifdef HAYLEN_EXTENSIONS
    // The curve of the mesh in 1 over meters, how far its normal turns across a pixel over how far the pixel spans, which the light under a scattering surface wraps around.
    curvature = length(fwidth(f.face_normal)) / max(length(fwidth(f.world_position)), 1e-6);
    thickness = s.thickness * haylen_model_scale;
#endif
#endif
#if defined(HAYLEN_COVERAGE) || defined(HAYLEN_CUT)
    if (cut) {
        discard;
    }
#endif
#if defined(HAYLEN_OUTLINE)
    // A pick takes the surface that its texel sees where its alpha reaches the least alpha of the pick.
    if (haylen_draw_outline.z > 0.5) {
        if (s.alpha < haylen_draw_outline.y) {
            discard;
        }

        haylen_frag_color = haylen_pick_texel(f.view_depth);
        return;
    }

    // Every sample that the surface covers writes 1, 1 where no surface of the G-buffer lies in front of it and the style, so once the samples resolve, the mask holds the share of the pixel that outlined surfaces cover, the share of it in sight and the style times the first share.
    float scene = haylen_scene_inverse_distance(haylen_view_depth_texel(haylen_view_depth_sampler, ivec2(gl_FragCoord.xy)), haylen_draw_depth);
    float seen = scene * f.view_depth * (1.0 - haylen_draw_outline.y) <= 1.0 ? 1.0 : 0.0;
    haylen_frag_color = vec4(1.0, seen, haylen_draw_outline.x, 1.0);
#elif defined(HAYLEN_GBUFFER)
    // The G-buffer keeps the normal, the roughness and the identity of the surface.
    haylen_frag_color = vec4(haylen_fold_normal(s.normal), s.roughness, haylen_identity);
#ifdef HAYLEN_MOTION
    // The pixels that the point of the surface moved by since the frame before, and its distance along the camera then. Both clip positions reach the fragment through the same interpolation, so a point that stays keeps no motion where a GPU snaps the corners of a triangle to its grid of subpixels, which moves the pixel of the fragment from the point.
    vec2 moved = (haylen_current_clip.xy / haylen_current_clip.w - haylen_previous_clip.xy / haylen_previous_clip.w) * vec2(0.5, -0.5);
    haylen_frag_motion = vec4(moved * haylen_motion_pixels.xy, haylen_previous_camera_depth, 1.0);
#endif
#elif defined(HAYLEN_REVEAL)
    // The revealage multiplies what it holds by 1 minus the alpha of the surface, which is 1 at every point that the alpha of an opaque, a masked or a hashed surface leaves.
    haylen_frag_color = vec4(haylen_draw_settings.z > 0.5 && haylen_draw_settings.z < 1.5 ? s.alpha : 1.0);
#elif !defined(HAYLEN_CASTER)
    vec4 result = vec4(s.base_color, s.alpha);
#ifdef HAYLEN_LIT
    HaylenLayers layers = HaylenLayers(s.specular, s.specular_color, s.clearcoat, coat_roughness, s.clearcoat_normal, s.sheen_color, s.sheen_roughness, s.iridescence, s.iridescence_ior, s.iridescence_thickness, s.anisotropy, s.anisotropy_direction, s.diffuse_transmission, s.diffuse_transmission_color, s.transmission_scatter, s.transmission_scatter_color, s.transmission_scatter_anisotropy, s.subsurface, s.subsurface_color, s.subsurface_radius, s.subsurface_anisotropy, curvature, thickness, s.shading, s.toon_bands, s.toon_softness, s.hair_shift, s.retroreflection);
#ifdef HAYLEN_LIGHTING
    haylen_lighting_fragment = f;
    haylen_lighting_surface = s;
#endif
    result.rgb = haylen_light_surface(s.normal, f.view_direction, f.world_position, f.face_normal, s.base_color, s.metallic, roughness, s.occlusion, s.transmission, s.ior, layers, s.baked_light) + s.emission;
#ifdef HAYLEN_TRANSMISSION
    result.rgb += through;
#endif
#ifdef HAYLEN_LAYERS
    if (s.shading == kHaylenShadingShadowOnly) {
        result = vec4(s.base_color, s.alpha * haylen_held_light());
    }
#endif
#endif
    // Opaque surfaces and the points that a hashed surface draws hide what lies behind them.
    if (haylen_draw_settings.z < 0.5 || (haylen_draw_settings.z > 2.5 && haylen_draw_settings.z < 3.5)) {
        result.a = 1.0;
    }
    vec3 shown = haylen_view_light(result.rgb);

    // A surface that dithers its light adds a noise of one step of a byte, which turns the bands of a smooth gradient into a grain that the eye does not see.
    if (haylen_draw_material.z > 0.5) {
        shown += (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5) / 255.0;
    }

    // Blended surfaces draw premultiplied by their alpha, unless their light already is, with the alpha that covers what lies behind them lowered by their additive share, the samples that a masked surface covers take its color as it is, and opaque surfaces keep an alpha of 1.
    bool premultiplied = haylen_draw_settings.z > 1.5 && haylen_draw_settings.z < 2.5 || haylen_draw_material.x > 0.5;
    haylen_frag_color = premultiplied ? vec4(shown, result.a) : vec4(shown * result.a, result.a);
    if (haylen_draw_settings.z > 0.5 && haylen_draw_settings.z < 1.5) {
        haylen_frag_color.a *= 1.0 - clamp(s.additive, 0.0, 1.0);
    }
#ifdef HAYLEN_ADDITIVE
    // A view whose camera clears only its depth keeps the additive share of the light of its blended surfaces in a second image, which the surfaces in front of it cover with the same blending, and the other surfaces add none.
    float added = haylen_draw_settings.z > 0.5 && haylen_draw_settings.z < 1.5 ? clamp(s.additive, 0.0, 1.0) : 0.0;
    haylen_frag_additive = vec4(haylen_frag_color.rgb * added, haylen_frag_color.a);
#endif

    // A surface of weighted transparency weighs its light and its alpha by its distance in meters, so near surfaces count more than far ones where several cover a pixel, within bounds that keep the sums of half floats from overflowing.
    if (haylen_draw_settings.z > 3.5) {
        float distance = max(f.view_depth, 0.0);
        haylen_frag_color *= clamp(1.0 / (1e-5 + pow(distance / 5.0, 2.0) + pow(distance / 200.0, 6.0)), 1e-3, 300.0);
    }
#elif defined(HAYLEN_DEPTH_MOMENTS)
    haylen_frag_moments = moments;
#elif defined(HAYLEN_TRANSMITTANCE)
    // A transparent caster lets through the share of the light that its alpha leaves uncovered, with the additive share of its light, which covers nothing, and of the share it covers, which scatters the light as an opaque surface does, its transmission through the faces that its volume reflects a share of, tinted by its base color and absorbed along its thickness, with the share of the scatter of its transmission that goes through tinted by its color. The map multiplies the light of every caster that a texel sees and keeps the depth of the nearest one in its alpha.
    float coverage = haylen_draw_settings.z > 0.5 && haylen_draw_settings.z < 1.5 ? clamp(s.alpha * (1.0 - clamp(s.additive, 0.0, 1.0)), 0.0, 1.0) : 1.0;
    vec3 passed = vec3(0.0);
    if (s.transmission > 0.0) {
        float reflectance = (s.ior - 1.0) / (s.ior + 1.0);
        float transmission = clamp(s.transmission, 0.0, 1.0);
        float scatter = clamp(s.transmission_scatter, 0.0, 1.0);
        float through = (1.0 + s.transmission_scatter_anisotropy) * 0.5;
        passed = (s.base_color * (1.0 - scatter) + s.transmission_scatter_color * (scatter * through)) * (transmission * (1.0 - s.metallic) * (1.0 - reflectance * reflectance));
        if (s.refraction != kHaylenRefractionThin && s.attenuation > 0.0) {
            passed *= pow(max(s.attenuation_color, vec3(1e-4)), vec3(s.thickness * haylen_model_scale * s.attenuation));
        }
    }
#ifdef HAYLEN_CAUSTICS
    // A volume that bends the light focuses it into caustics on what lies behind it, which brighten its tinted shadow where its bent rays meet.
    if (s.refraction != kHaylenRefractionThin && s.thickness > 0.0) {
        passed *= focus;
    }
#endif
    haylen_frag_transmittance = vec4(vec3(1.0 - coverage) + coverage * passed, depth_written);
#endif
}
@end

@program surface3d haylen_surface3d_vs haylen_surface3d_fs

// The variants of a surface shader that declares none of its own. Unlit surfaces take texture coordinates, vertex colors and a mask, lit ones also normals with or without tangents, shadows and the light of the screen, transmissive ones read the shadows and the light of the screen always, the G-buffer takes what the hook reads with the motion, the revealage of weighted transparency what its alpha reads, and the shadow maps what the alpha of a mask reads with the moments of the variance filters, or what the color and alpha of a transparent surface read for the transmittance map, with the normals for its caustics, soft surfaces, which blend, take no mask, the blended surfaces of a view whose camera clears only its depth take what the other view variants take but a mask, with `additive`, and the mask of outlines takes what the G-buffer takes but the motion. Lit surfaces that read shadows take the soft filters of their lights, and every variant compiles with and without a skin and morph targets, which the shadow maps of depth also take as positions that a compute program bent, with `preskinned`. The views of two eyes that a pass of two views draws at once take every variant of the views, soft, transmissive and `additive` ones among them, the G-buffer of their depth prepass, the revealage and the mask of their outlines again with `stereo`, and the casters of their planar shadows without the moments and the transmittance.
@variants * [uv] [color] [mask] [logdepth] [skin] [morph]
@variants * (lit) [normal|normal tangent] [uv] [color] [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants * (lit) [normal|normal tangent] [uv] [color] (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth] [skin] [morph]
@variants * (gbuffer) [normal|normal tangent] [uv] [color] [mask] [motion] [logdepth] [skin] [morph]
@variants * (reveal) [normal|normal tangent] [uv] [color] [logdepth] [skin] [morph]
@variants * (caster) [uv] [color] [mask] [skin|morph|skin morph|preskinned] [depthmoments]
@variants * (caster) (transmittance) [uv] [color] [skin] [morph]
@variants * (caster) (transmittance) (caustics) [normal|normal tangent] [uv] [color] [skin] [morph]
@variants * (lit) [normal|normal tangent] [uv] [color] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] (soft) [logdepth] [skin] [morph]
@variants * [uv] [color] (soft) [logdepth] [skin] [morph]
@variants * (outline) [normal|normal tangent] [uv] [color] [mask] [logdepth] [skin] [morph]
@variants * (additive) [uv] [color] [logdepth] [skin] [morph]
@variants * (additive) (lit) [normal|normal tangent] [uv] [color] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants * (additive) (lit) [normal|normal tangent] [uv] [color] (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth] [skin] [morph]
@variants * (additive) (lit) [normal|normal tangent] [uv] [color] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] (soft) [logdepth] [skin] [morph]
@variants * (additive) [uv] [color] (soft) [logdepth] [skin] [morph]
@variants * (stereo) [uv] [color] [mask] [logdepth] [skin] [morph]
@variants * (stereo) (lit) [normal|normal tangent] [uv] [color] [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants * (stereo) (gbuffer) [normal|normal tangent] [uv] [color] [mask] [motion] [logdepth] [skin] [morph]
@variants * (stereo) (caster) [uv] [color] [mask] [skin] [morph]
@variants * (stereo) (lit) [normal|normal tangent] [uv] [color] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] (soft) [logdepth] [skin] [morph]
@variants * (stereo) [uv] [color] (soft) [logdepth] [skin] [morph]
@variants * (stereo) (outline) [normal|normal tangent] [uv] [color] [mask] [logdepth] [skin] [morph]
@variants * (stereo) (lit) [normal|normal tangent] [uv] [color] (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth] [skin] [morph]
@variants * (stereo) (reveal) [normal|normal tangent] [uv] [color] [logdepth] [skin] [morph]
@variants * (stereo) (additive) [uv] [color] [logdepth] [skin] [morph]
@variants * (stereo) (additive) (lit) [normal|normal tangent] [uv] [color] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants * (stereo) (additive) (lit) [normal|normal tangent] [uv] [color] (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth] [skin] [morph]
@variants * (stereo) (additive) (lit) [normal|normal tangent] [uv] [color] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] (soft) [logdepth] [skin] [morph]
@variants * (stereo) (additive) [uv] [color] (soft) [logdepth] [skin] [morph]
