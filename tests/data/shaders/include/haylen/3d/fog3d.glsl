// The names that a graph of a volume of fog builds on.
@include haylen/3d/surface3d.glsl

@block haylen_fog3d_vertex
void haylen_fog_volume(inout HaylenVertex v) {
    v.custom0 = vec4(v.object_position, 0.0);
    v.custom1 = vec4(v.eye - v.model[3].xyz, 0.0);
}
@end

@block haylen_fog3d_fragment
struct HaylenFogSegment {
    vec3 start;
    vec3 end;
    float meters;
};

HaylenFogSegment haylen_fog_segment(HaylenFragment f) {
    if (any(greaterThan(abs(f.custom1.xyz), vec3(0.5))) && !gl_FrontFacing) {
        discard;
    }
    vec3 along = f.custom0.xyz - f.custom1.xyz;
    HaylenFogSegment segment;
    segment.start = f.world_position;
    segment.end = f.world_position + along * min(haylen_scene_distance(), 1.0);
    segment.meters = distance(segment.start, segment.end);
    return segment;
}
@end

@variants surface3d (fragdepth) (soft)
