// The names of the surface library of Haylen that material graphs build on, over the least code that gives them a meaning.
@feature gbuffer HAYLEN_GBUFFER
@feature lit HAYLEN_LIT
@feature extensions HAYLEN_EXTENSIONS
@feature normal HAYLEN_NORMAL
@feature tangent HAYLEN_TANGENT
@feature uv HAYLEN_UV
@feature color HAYLEN_COLOR
@feature shadows HAYLEN_SHADOWS
@feature soft HAYLEN_SOFT
@feature additive HAYLEN_ADDITIVE
@feature fragdepth HAYLEN_FRAGMENT_DEPTH
@attributes color tangent

@block haylen_draw_block3d
layout(binding=0) uniform haylen_draw3d {
    mat4 haylen_view_projection;
    mat4 haylen_draw_model;
    vec4 haylen_draw_eye;
    vec4 haylen_draw_light;
    float haylen_draw_time;
};
@end

@vs haylen_surface3d_vs
@include_block haylen_draw_block3d
in vec3 position;
out vec3 haylen_world_place;
out vec4 haylen_custom0;
out vec4 haylen_custom1;
#ifdef HAYLEN_NORMAL
in vec3 normal;
out vec3 haylen_world_normal;
#endif
#ifdef HAYLEN_TANGENT
in vec4 tangent;
out vec4 haylen_world_tangent;
#endif
#ifdef HAYLEN_UV
in vec2 uv0;
out vec2 haylen_uv;
#endif
#ifdef HAYLEN_COLOR
in vec4 color0;
out vec4 haylen_color;
#endif

struct HaylenVertex {
    vec3 object_position;
    vec3 world_position;
    vec3 world_normal;
    vec2 uv;
    vec4 color;
    vec4 custom0;
    vec4 custom1;
    mat4 model;
    float time;
    vec3 eye;
};

@include_block surface_vertex

void main() {
    HaylenVertex v;
    v.object_position = position;
    v.model = haylen_draw_model;
    v.world_position = (v.model * vec4(position, 1.0)).xyz;
    v.world_normal = vec3(0.0, 1.0, 0.0);
    v.uv = vec2(0.0);
    v.color = vec4(1.0);
    v.custom0 = vec4(0.0);
    v.custom1 = vec4(0.0);
    v.time = haylen_draw_time;
    v.eye = haylen_draw_eye.xyz;
#ifdef HAYLEN_NORMAL
    v.world_normal = normalize(mat3(v.model) * normal);
#endif
#ifdef HAYLEN_UV
    v.uv = uv0;
#endif
#ifdef HAYLEN_COLOR
    v.color = color0;
#endif
    haylen_vertex(v);

    haylen_world_place = v.world_position;
    haylen_custom0 = v.custom0;
    haylen_custom1 = v.custom1;
#ifdef HAYLEN_NORMAL
    haylen_world_normal = v.world_normal;
#endif
#ifdef HAYLEN_TANGENT
    haylen_world_tangent = vec4(mat3(v.model) * tangent.xyz, tangent.w);
#endif
#ifdef HAYLEN_UV
    haylen_uv = v.uv;
#endif
#ifdef HAYLEN_COLOR
    haylen_color = v.color;
#endif
    gl_Position = haylen_view_projection * vec4(v.world_position, 1.0);
}
@end

@fs haylen_surface3d_fs
@include_block haylen_draw_block3d
in vec3 haylen_world_place;
in vec4 haylen_custom0;
in vec4 haylen_custom1;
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
layout(location=0) out vec4 frag_color;
#ifdef HAYLEN_GBUFFER
layout(location=1) out vec4 frag_normal;
#endif

const int kHaylenShadingStandard = 0;
const int kHaylenShadingToon = 1;
const int kHaylenShadingHair = 2;

struct HaylenFragment {
    vec3 world_position;
    vec3 face_normal;
    vec4 world_tangent;
    vec2 uv;
    vec4 color;
    vec4 custom0;
    vec4 custom1;
    vec3 view_direction;
    vec3 ray_direction;
    float view_depth;
    float time;
};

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
    float additive;
    int shading;
    float toon_bands;
    float toon_softness;
    vec3 anisotropy_direction;
    float hair_shift;
};

#ifdef HAYLEN_SOFT
@sample_type haylen_scene_depth depth
@sampler_type haylen_scene_sampler nonfiltering
layout(binding=16) uniform texture2D haylen_scene_depth;
layout(binding=8) uniform sampler haylen_scene_sampler;
#endif

float haylen_scene_distance() {
#ifdef HAYLEN_SOFT
    return 0.1 / max(texelFetch(sampler2D(haylen_scene_depth, haylen_scene_sampler), ivec2(gl_FragCoord.xy), 0).r, 1e-6);
#else
    return -1.0;
#endif
}

mat3 haylen_tangent_frame(HaylenFragment f, vec3 n) {
#ifdef HAYLEN_TANGENT
    vec3 along = normalize(f.world_tangent.xyz);
    return mat3(along, cross(n, along) * f.world_tangent.w, n);
#else
    vec3 along = normalize(dFdx(f.world_position) * dFdy(f.uv).y - dFdy(f.world_position) * dFdx(f.uv).y);
    return mat3(along, cross(n, along), n);
#endif
}

vec3 haylen_map_normal(HaylenFragment f, vec3 tangent_normal) {
    return normalize(haylen_tangent_frame(f, f.face_normal) * tangent_normal);
}

@include_block surface_fragment

void main() {
    HaylenFragment f;
    f.world_position = haylen_world_place;
    f.view_direction = normalize(haylen_draw_eye.xyz - haylen_world_place);
    f.ray_direction = -f.view_direction;
    f.view_depth = distance(haylen_draw_eye.xyz, haylen_world_place);
    f.face_normal = normalize(cross(dFdx(haylen_world_place), dFdy(haylen_world_place)));
    f.world_tangent = vec4(1.0, 0.0, 0.0, 1.0);
    f.uv = vec2(0.0);
    f.color = vec4(1.0);
    f.custom0 = haylen_custom0;
    f.custom1 = haylen_custom1;
    f.time = haylen_draw_time;
#ifdef HAYLEN_NORMAL
    f.face_normal = normalize(haylen_world_normal);
#endif
#ifdef HAYLEN_TANGENT
    f.world_tangent = haylen_world_tangent;
#endif
#ifdef HAYLEN_UV
    f.uv = haylen_uv;
#endif
#ifdef HAYLEN_COLOR
    f.color = haylen_color;
#endif

    HaylenSurface s = HaylenSurface(f.world_position, vec3(1.0), 1.0, 0.0, 0.5, f.face_normal, 1.0, vec3(0.0), 0.0, 1.5, 0.0, kHaylenShadingStandard, 3.0, 0.1, vec3(1.0, 0.0, 0.0), 0.0);
    haylen_surface(f, s);

    vec3 color = s.base_color * s.occlusion * (1.0 - s.metallic * 0.5) + s.emission;
#ifdef HAYLEN_LIT
    float facing = max(dot(s.normal, haylen_draw_light.xyz), 0.0);
#ifdef HAYLEN_EXTENSIONS
    if (s.shading == kHaylenShadingToon) {
        facing = floor(facing * s.toon_bands + s.toon_softness) / s.toon_bands;
    } else if (s.shading == kHaylenShadingHair) {
        facing = sqrt(max(1.0 - pow(dot(s.anisotropy_direction, haylen_draw_light.xyz) + s.hair_shift, 2.0), 0.0));
    }
#endif
    color *= facing + s.roughness * 0.1 + s.transmission / s.ior;
#endif
#ifdef HAYLEN_SHADOWS
    color *= haylen_draw_light.w;
#endif
#ifdef HAYLEN_ADDITIVE
    s.alpha *= 1.0 - s.additive;
#endif
#ifdef HAYLEN_GBUFFER
    frag_normal = vec4(s.normal, s.roughness);
#endif
    frag_color = vec4(color, s.alpha);
#ifdef HAYLEN_FRAGMENT_DEPTH
    vec4 clip = haylen_view_projection * vec4(s.position, 1.0);
    gl_FragDepth = clip.z / clip.w;
#endif
}
@end

@program surface3d haylen_surface3d_vs haylen_surface3d_fs

@variants * [uv] [color] [soft]
@variants * (lit) [normal|normal tangent] [uv] [color] [shadows]
@variants * (gbuffer) [normal|normal tangent] [uv]
@variants * (additive) [uv] (soft)
