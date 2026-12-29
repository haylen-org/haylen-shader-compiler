// The inputs of a fragment stage in every shape and interpolation, some of which the vertex stage alone declares.
@vs varyings_vs
in vec4 position;
in vec4 values;
in ivec3 whole;
out vec3 smooth_vector;
out float smooth_number;
noperspective out vec2 flat_plane;
centroid out vec2 inner;
flat out ivec3 whole_vector;
flat out uint bits;
flat out float still;
out vec4 unread;
out vec2 pairs[2];
out mat3 frame;

void main() {
    smooth_vector = values.xyz;
    smooth_number = values.w;
    flat_plane = values.xy;
    inner = values.zw;
    whole_vector = whole;
    bits = uint(gl_VertexIndex);
    still = values.x;
    unread = values * 2.0;
    pairs[0] = values.xy;
    pairs[1] = values.zw;
    frame = mat3(values.xyz, values.yzx, values.zxy);
    gl_Position = position;
}
@end

@fs varyings_fs
in mat3 frame;
in vec2 pairs[2];
flat in float still;
flat in uint bits;
flat in ivec3 whole_vector;
centroid in vec2 inner;
noperspective in vec2 flat_plane;
in float smooth_number;
in vec3 smooth_vector;
layout(location=0) out vec4 frag_first;
layout(location=1) out vec4 frag_second;
layout(location=2) out vec4 frag_third;
layout(location=3) out vec4 frag_fourth;

void main() {
    frag_first = vec4(smooth_vector, smooth_number);
    frag_second = vec4(flat_plane, inner);
    frag_third = vec4(vec3(whole_vector), float(bits & 7u) + still);
    frag_fourth = vec4(frame * vec3(pairs[0], pairs[1].x), gl_FrontFacing ? gl_FragCoord.x : gl_FragCoord.w);
}
@end

@program varyings varyings_vs varyings_fs
