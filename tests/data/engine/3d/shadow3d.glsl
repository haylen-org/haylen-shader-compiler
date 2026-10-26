// The program of the shadow casters of 3D, which draws the depth of a mesh as a light sees it into a tile of the shadow atlas and writes no color. The renderer compiles it with `HAYLEN_MASK` for a caster that casts only where its alpha reaches the cutoff of its material or the threshold of hashed alpha, with `HAYLEN_UV` for a base color texture and `HAYLEN_COLOR` for the colors of the vertices, which the alpha reads.
@feature uv HAYLEN_UV
@feature color HAYLEN_COLOR
@feature mask HAYLEN_MASK
@include haylen/alpha3d.glsl
@vs shadow3d_vs
layout(binding=0) uniform shadow3d_view {
    mat4 view_projection;
};

// The block of the instance that the mesh program reads too, of which this program reads the world matrix and the tint.
layout(binding=1) uniform shadow3d_instance {
    mat4 model;
    mat4 normal_model;
    vec4 tint;
};

in vec3 position;
#ifdef HAYLEN_MASK
#ifdef HAYLEN_UV
in vec2 uv0;
out vec2 uv;
#endif
#ifdef HAYLEN_COLOR
in vec4 color;
out vec4 vertex_color;
#endif
out vec3 object_position;
flat out float instance_alpha;
#endif

void main() {
    gl_Position = view_projection * (model * vec4(position, 1.0));
#ifdef HAYLEN_MASK
#ifdef HAYLEN_UV
    uv = uv0;
#endif
#ifdef HAYLEN_COLOR
    vertex_color = color;
#endif
    object_position = position;
    instance_alpha = tint.a;
#endif
}
@end

@fs shadow3d_fs
#ifdef HAYLEN_MASK
// The base color of the material in linear light and its settings, of which this program reads the alpha cutoff, whether the caster casts against the threshold of hashed alpha, 3 in the third number, and the turn of its noise, as the mesh program lays them out.
layout(binding=2) uniform shadow3d_material {
    vec4 base_color;
    vec4 material_settings;
};

#ifdef HAYLEN_UV
layout(binding=0) uniform texture2D base_color_texture;
layout(binding=0) uniform sampler base_color_sampler;
in vec2 uv;
#endif
#ifdef HAYLEN_COLOR
in vec4 vertex_color;
#endif
in vec3 object_position;
flat in float instance_alpha;

@include_block haylen_alpha3d
#endif

void main() {
#ifdef HAYLEN_MASK
    float alpha = base_color.a * instance_alpha;
#ifdef HAYLEN_UV
    alpha *= texture(sampler2D(base_color_texture, base_color_sampler), uv).a;
#endif
#ifdef HAYLEN_COLOR
    alpha *= vertex_color.a;
#endif
    float threshold = material_settings.z > 2.5 ? haylen_hashed_alpha_threshold(object_position, gl_FragCoord.xy, material_settings.w) : material_settings.x;
    if (alpha < threshold) {
        discard;
    }
#endif
}
@end

@program shadow3d shadow3d_vs shadow3d_fs
@variants shadow3d [mask|uv mask|color mask|uv color mask]
