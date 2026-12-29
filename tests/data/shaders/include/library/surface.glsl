// A small library of lit surfaces, which declares the features, the variants and the program of every file that includes it. The file that includes it gives the blocks "surface_vertex" and "surface_fragment".
@feature lit SURFACE_LIT
@feature normal SURFACE_NORMAL
@feature uv SURFACE_UV
@feature color SURFACE_COLOR
@feature mask SURFACE_MASK
@feature shadows SURFACE_SHADOWS
@constant soft SURFACE_SOFT_SHADOWS
@constant wide SURFACE_WIDE_SHADOWS
@feature gbuffer SURFACE_GBUFFER
@feature caster SURFACE_CASTER
@feature logdepth SURFACE_LOG_DEPTH
@feature stereo SURFACE_STEREO
@attributes color

@block surface_view
layout(binding=0) uniform surface_view {
    mat4 view_projection[2];
    vec4 eye;
    vec4 light_direction;
    float view_time;
    int light_count;
};
@end

@vs surface_vs
@requires multiview feature=stereo
@include_block surface_view
layout(binding=1) uniform surface_draw {
    mat4 model;
    ivec4 draw_instances;
};
in vec3 position;
#ifdef SURFACE_NORMAL
in vec3 normal;
out vec3 world_normal;
#endif
#if defined(SURFACE_UV) || defined(SURFACE_MASK)
in vec2 uv0;
out vec2 uv;
#endif
#ifdef SURFACE_COLOR
in vec4 color0;
out vec4 vertex_color;
#endif
#ifdef SURFACE_LOG_DEPTH
out float clip_w;
#endif
out vec4 world_position;
flat out int instance;

// The transforms of the instances come from a storage buffer, or from a texture on the devices without one.
#ifdef HAYLEN_STORAGE_BUFFERS
layout(binding=0) readonly buffer surface_instances {
    mat4 instance_models[];
};

mat4 instance_model(int index) {
    return instance_models[index];
}
#else
@sample_type instance_texture unfilterable_float
@sampler_type instance_sampler nonfiltering
layout(binding=0) uniform texture2D instance_texture;
layout(binding=0) uniform sampler instance_sampler;

mat4 instance_model(int index) {
    mat4 found;
    for (int column = 0; column < 4; ++column) {
        found[column] = texelFetch(sampler2D(instance_texture, instance_sampler), ivec2(column, index), 0);
    }
    return found;
}
#endif

@include_block surface_vertex

void main() {
    instance = gl_InstanceIndex + draw_instances.x;
    mat4 placed = model * instance_model(instance);
    world_position = placed * vec4(position, 1.0);
    move_vertex(world_position.xyz, view_time);
#ifdef SURFACE_NORMAL
    world_normal = transpose(inverse(mat3(placed))) * normal;
#endif
#if defined(SURFACE_UV) || defined(SURFACE_MASK)
    uv = uv0;
#endif
#ifdef SURFACE_COLOR
    vertex_color = color0;
#endif
#ifdef SURFACE_STEREO
    gl_Position = view_projection[gl_ViewIndex] * world_position;
#else
    gl_Position = view_projection[0] * world_position;
#endif
#ifdef SURFACE_LOG_DEPTH
    clip_w = 1.0 + gl_Position.w;
#endif
}
@end

@fs surface_fs
@include_block surface_view
@include_block srgb
in vec4 world_position;
flat in int instance;
#ifdef SURFACE_NORMAL
in vec3 world_normal;
#endif
#if defined(SURFACE_UV) || defined(SURFACE_MASK)
in vec2 uv;
#endif
#ifdef SURFACE_COLOR
in vec4 vertex_color;
#endif
#ifdef SURFACE_LOG_DEPTH
in float clip_w;
#endif

struct Surface {
    vec3 base_color;
    float alpha;
    float roughness;
    vec3 normal;
};

@include_block surface_fragment

#ifdef SURFACE_SHADOWS
@sample_type shadow_texture depth
layout(binding=4) uniform texture2DArray shadow_texture;
layout(binding=4) uniform samplerShadow shadow_sampler;

float lit_share(vec3 place) {
    float share = 0.0;
    int reach = 0;
    bool far = place.z > 0.5;
    if (SURFACE_SOFT_SHADOWS || far) {
        reach = 1;
    }
    if (SURFACE_WIDE_SHADOWS && far) {
        reach = 2;
    }
    for (int y = -reach; y <= reach; ++y) {
        for (int x = -reach; x <= reach; ++x) {
            vec2 texel = vec2(float(x), float(y)) / 1024.0;
            share += texture(sampler2DArrayShadow(shadow_texture, shadow_sampler), vec4(place.xy + texel, 0.0, place.z));
        }
    }
    return share / float((2 * reach + 1) * (2 * reach + 1));
}
#endif

#ifdef SURFACE_LIT
vec3 light(Surface surface, vec3 view) {
    vec3 lit = vec3(0.0);
    for (int index = 0; index < light_count; ++index) {
        vec3 toward = normalize(light_direction.xyz + vec3(float(index)));
        float facing = dot(surface.normal, toward);
        if (facing <= 0.0) {
            continue;
        }
        vec3 halfway = normalize(toward + view);
        lit += surface.base_color * facing + pow(max(dot(surface.normal, halfway), 0.0), 2.0 / max(surface.roughness, 0.01));
    }
    return lit;
}
#endif

#ifdef SURFACE_CASTER
void main() {
#ifdef SURFACE_MASK
    Surface surface = Surface(vec3(1.0), 1.0, 1.0, vec3(0.0));
    shade(surface);
    if (surface.alpha < 0.5) {
        discard;
    }
#endif
}
#else
layout(location=0) out vec4 frag_color;
#ifdef SURFACE_GBUFFER
layout(location=1) out vec4 frag_normal;
layout(location=2) out uvec4 frag_instance;
#endif

void main() {
    vec3 view = normalize(eye.xyz - world_position.xyz);
    vec3 face = normalize(cross(dFdx(world_position.xyz), dFdy(world_position.xyz)));
#ifdef SURFACE_NORMAL
    face = normalize(gl_FrontFacing ? world_normal : -world_normal);
#endif
    Surface surface = Surface(vec3(1.0), 1.0, 0.5, face);
    shade(surface);
#ifdef SURFACE_COLOR
    surface.base_color *= to_linear(vertex_color.rgb);
    surface.alpha *= vertex_color.a;
#endif
#ifdef SURFACE_MASK
    // The edge of the mask fades over one pixel.
    surface.alpha = clamp((surface.alpha - 0.5) / max(fwidth(surface.alpha), 1e-4) + 0.5, 0.0, 1.0);
    if (surface.alpha == 0.0) {
        discard;
    }
#endif

    vec3 color = surface.base_color;
#ifdef SURFACE_LIT
    color = light(surface, view);
#endif
#ifdef SURFACE_SHADOWS
    color *= lit_share(world_position.xyz);
#endif
#ifdef SURFACE_GBUFFER
    frag_normal = vec4(surface.normal * 0.5 + 0.5, surface.roughness);
    frag_instance = uvec4(uint(instance), 0u, 0u, 1u);
#endif
    frag_color = vec4(to_srgb(color), surface.alpha);
#ifdef SURFACE_LOG_DEPTH
    gl_FragDepth = log2(clip_w) * 0.0625;
#endif
}
#endif
@end

@program surface surface_vs surface_fs

@variants * [uv] [color] [mask] [logdepth]
@variants * (lit) [normal] (shadows) [soft] [wide]
@variants * (gbuffer) (normal) [uv]
@variants * (caster) [mask]
@variants * (stereo) (lit) (normal) [shadows soft wide]
