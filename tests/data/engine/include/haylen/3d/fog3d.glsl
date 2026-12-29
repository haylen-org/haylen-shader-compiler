// The fog volume contract of 3D on the surface contract of `haylen/3d/surface3d.glsl`, which the surface shaders of volumes of fog of an app or a plugin include: a box mesh from -0.5 to 0.5 along each axis, such as `graphics3d.newBoxMesh` of size 1, which the matrix of its instance places, scales and turns, that a blended, unlit, double-sided and soft material draws as the fog inside it, seen from outside or from within. A source pastes `haylen_fog3d_vertex` into its `surface_vertex` block and calls `haylen_fog_volume` from its vertex hook, pastes `haylen_fog3d_fragment` into its `surface_fragment` block and finds the part of the ray of each pixel that crosses the box in front of the opaque surfaces of the view with `haylen_fog_segment`, then marches the density of the fog along it, moves the point of the surface to the start of the segment and gives it the color of the fog with the share of the light behind that the fog hides as its alpha. Each pixel draws once: from outside through the faces that face the camera, and from within through the faces behind the camera, whose depth moves to the start of the segment, so the fog in front of a surface that hides the far side of the box still draws. The library declares the variants of a volume, which write the depth of the point they move and fade where they meet the surfaces behind them, with the variants of `additive` in a view whose camera clears only its depth.
@include haylen/3d/surface3d.glsl

@block haylen_fog3d_vertex
// Hands the fragment stage the position of the vertex and the eye of the camera in the space of the box, the first three numbers of `custom0` and `custom1`.
void haylen_fog_volume(inout HaylenVertex v) {
    // The rows of the inverse of the axes of the box are the cross products of the other two axes over the determinant.
    vec3 offset = v.eye - v.model[3].xyz;
    vec3 across_x = cross(v.model[1].xyz, v.model[2].xyz);
    vec3 across_y = cross(v.model[2].xyz, v.model[0].xyz);
    vec3 across_z = cross(v.model[0].xyz, v.model[1].xyz);
    float determinant = dot(v.model[0].xyz, across_x);
    v.custom0 = vec4(v.object_position, 0.0);
    v.custom1 = vec4(vec3(dot(across_x, offset), dot(across_y, offset), dot(across_z, offset)) / determinant, 0.0);
}
@end

@block haylen_fog3d_fragment
// The part of the ray of a pixel inside the box and in front of the opaque surfaces of the view: its start and its end in the world, and its length in meters, 0 where the ray misses the fog.
struct HaylenFogSegment {
    vec3 start;
    vec3 end;
    float meters;
};

// Finds the segment of the ray from the eye through the point of the face that the pixel draws, where the point of the face lies at 1 along the ray. A face that turns away from a camera outside the box draws nothing, since the face in front of it draws the segment.
HaylenFogSegment haylen_fog_segment(HaylenFragment f) {
    vec3 eye = f.custom1.xyz;
    vec3 along = f.custom0.xyz - eye;
    bool outside = any(greaterThan(abs(eye), vec3(0.5)));
    if (outside && !gl_FrontFacing) {
        discard;
    }

    vec3 inverse_along = 1.0 / (along + vec3(equal(along, vec3(0.0))) * 1e-6);
    vec3 low = (vec3(-0.5) - eye) * inverse_along;
    vec3 high = (vec3(0.5) - eye) * inverse_along;
    vec3 nearest = min(low, high);
    vec3 farthest = max(low, high);
    float enter = max(max(max(nearest.x, nearest.y), nearest.z), 1e-4);
    float leave = min(min(farthest.x, farthest.y), farthest.z);

    // The depth along the camera grows with the distance along the ray, so the opaque surface behind the pixel lies at the share of its distance over the distance of the face.
    float scene = haylen_scene_distance();
    if (scene > 0.0) {
        leave = min(leave, scene / max(f.view_depth, 1e-6));
    }

    vec3 world_eye = haylen_draw_eye;
    vec3 world_along = f.world_position - world_eye;
    HaylenFogSegment segment;
    segment.start = world_eye + world_along * enter;
    segment.end = world_eye + world_along * max(leave, enter);
    segment.meters = max(leave - enter, 0.0) * length(world_along);
    return segment;
}
@end

@variants surface3d (fragdepth) (soft) [logdepth]
@variants surface3d (additive) (fragdepth) (soft) [logdepth]
