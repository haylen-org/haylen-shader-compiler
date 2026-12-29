// The names that a graph of particles builds on.
@include haylen/3d/surface3d.glsl

@block haylen_particle3d_vertex
void haylen_particle_billboard(inout HaylenVertex v) {
    v.world_position = v.model[3].xyz + v.object_position;
    v.world_normal = normalize(v.eye - v.world_position);
    v.uv = v.object_position.xy + 0.5;
}
@end

@variants surface3d (lit) (normal) (uv) [soft]
@variants surface3d (additive) (uv)
