// The names that a graph of a sky builds on.
@include haylen/3d/surface3d.glsl

@block haylen_skydome3d_vertex
void haylen_skydome(inout HaylenVertex v) {
    v.world_position += v.eye - v.model[3].xyz;
}
@end

@variants surface3d [gbuffer]
