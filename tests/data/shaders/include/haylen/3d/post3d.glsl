// The names that a graph of a post material builds on.
@vs haylen_post3d_vs
out vec2 uv;

void main() {
    uv = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
}
@end

@block haylen_post3d_fragment
layout(binding=0) uniform haylen_post3d_params {
    vec4 haylen_post_size;
};
layout(binding=0) uniform texture2D haylen_post_image;
layout(binding=0) uniform sampler haylen_post_sampler;
in vec2 uv;
out vec4 frag_color;

struct HaylenPost {
    vec2 uv;
    vec4 color;
};

vec4 haylen_post_read(vec2 place) {
    return textureLod(sampler2D(haylen_post_image, haylen_post_sampler), place, 0.0);
}
@end

@block haylen_post3d_depth
@sample_type haylen_post_depth depth
@sampler_type haylen_post_depth_sampler nonfiltering
layout(binding=2) uniform texture2D haylen_post_depth;
layout(binding=2) uniform sampler haylen_post_depth_sampler;

float haylen_post_distance(vec2 place) {
    return 0.1 / max(texelFetch(sampler2D(haylen_post_depth, haylen_post_depth_sampler), ivec2(place * haylen_post_size.xy), 0).r, 1e-6);
}
@end

@block haylen_post3d_normals
@sampler_type haylen_post_normals_sampler nonfiltering
layout(binding=3) uniform texture2D haylen_post_normals;
layout(binding=3) uniform sampler haylen_post_normals_sampler;

vec3 haylen_post_normal(vec2 place) {
    return texelFetch(sampler2D(haylen_post_normals, haylen_post_normals_sampler), ivec2(place * haylen_post_size.xy), 0).rgb * 2.0 - 1.0;
}
@end

@block haylen_post3d_main
void main() {
    frag_color = haylen_post(HaylenPost(uv, haylen_post_read(uv)));
}
@end
