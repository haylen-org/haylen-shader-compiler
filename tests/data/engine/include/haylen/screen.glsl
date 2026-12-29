// The vertex stage of the programs that cover the viewport with one triangle, such as compositing, the filters of images and the output of a 3D view. The block `haylen_screen_vertex` holds its body, which `haylen/3d/output3d.glsl` pastes into the vertex stage of tone mappings, and the block `haylen_screen_corner` the placement of the triangle, which the vertex stage of `haylen/3d/stereo3d.glsl` shares.
@block haylen_screen_corner
layout(binding=1) uniform haylen_screen_vs_params {
    // The columns of the turn of the positions in clip space, which the turned images of a swapchain pass need and which is the identity elsewhere.
    vec4 turn;
};

out vec2 uv;

// A single triangle covers the viewport with texture coordinates whose origin is the top-left corner.
void haylen_screen_place() {
    vec2 corner = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    gl_Position = vec4(mat2(turn.xy, turn.zw) * (corner * 2.0 - 1.0), 0.0, 1.0);
    uv = vec2(corner.x, 1.0 - corner.y);
}
@end

@block haylen_screen_vertex
@include_block haylen_screen_corner

void main() {
    haylen_screen_place();
}
@end

@vs screen_vs
@include_block haylen_screen_vertex
@end
