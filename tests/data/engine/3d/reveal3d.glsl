// The program of the revealage of weighted transparency in 3D, which draws the alpha of a blended surface of a view, so the blending of its image keeps the product of 1 minus the alpha of every surface that covers a pixel, the share of what lies behind them that still shows. The renderer compiles it with `HAYLEN_UV` for a base color texture, `HAYLEN_COLOR` for the colors of the vertices and `HAYLEN_LOG_DEPTH` for a view whose camera spreads its depth by the logarithm of the distance, as the mesh program does.
@feature uv HAYLEN_UV
@feature color HAYLEN_COLOR
@feature logdepth HAYLEN_LOG_DEPTH
@include haylen/view3d.glsl
@vs reveal3d_vs
// The blocks of the view and of the instance that the mesh program reads, of which this program reads the matrix of the view, the rows of its depth, the world matrix and the tint.
layout(binding=0) uniform reveal3d_view {
    mat4 view_projection;
    vec4 view_depth_row;
    vec4 clip_depth;
};

layout(binding=1) uniform reveal3d_instance {
    mat4 model;
    mat4 normal_model;
    vec4 tint;
};

in vec3 position;
#ifdef HAYLEN_UV
in vec2 uv0;
out vec2 uv;
#endif
#ifdef HAYLEN_COLOR
in vec4 color;
out vec4 vertex_color;
#endif
#ifdef HAYLEN_LOG_DEPTH
out float view_depth;
#endif
flat out float instance_alpha;

void main() {
    vec4 world = model * vec4(position, 1.0);
    gl_Position = view_projection * world;
#ifdef HAYLEN_LOG_DEPTH
    view_depth = dot(view_depth_row, world);
    gl_Position.z = view_depth * clip_depth.x + clip_depth.y;
#endif
#ifdef HAYLEN_UV
    uv = uv0;
#endif
#ifdef HAYLEN_COLOR
    vertex_color = color;
#endif
    instance_alpha = tint.a;
}
@end

@fs reveal3d_fs
// The base color of the material in linear light, of which this program reads the alpha.
layout(binding=2) uniform reveal3d_material {
    vec4 base_color;
};

#ifdef HAYLEN_LOG_DEPTH
// The rows of the lights block of the mesh program up to the logarithmic depth of the view, which this program reads to write the depth that the mesh program writes.
layout(binding=3) uniform reveal3d_lights {
    vec4 eye;
    vec4 light_counts;
    vec4 depth_row;
    vec4 log_depth;
};
in float view_depth;
#endif
#ifdef HAYLEN_UV
layout(binding=0) uniform texture2D base_color_texture;
layout(binding=0) uniform sampler base_color_sampler;
in vec2 uv;
#endif
#ifdef HAYLEN_COLOR
in vec4 vertex_color;
#endif
flat in float instance_alpha;

layout(location=0) out vec4 frag_alpha;

@include_block haylen_view3d

void main() {
#ifdef HAYLEN_LOG_DEPTH
    gl_FragDepth = haylen_log_depth(view_depth, log_depth);
#endif
    float alpha = base_color.a * instance_alpha;
#ifdef HAYLEN_UV
    alpha *= texture(sampler2D(base_color_texture, base_color_sampler), uv).a;
#endif
#ifdef HAYLEN_COLOR
    alpha *= vertex_color.a;
#endif
    frag_alpha = vec4(alpha);
}
@end

@program reveal3d reveal3d_vs reveal3d_fs
@variants reveal3d [uv] [color] [logdepth]
