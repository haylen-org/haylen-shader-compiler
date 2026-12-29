// The sky dome contract of 3D on the surface contract of `haylen/3d/surface3d.glsl`, which the surface shaders of skies of an app or a plugin include: a closed mesh around the camera, such as a sphere or a box larger than the world that the view shows and inside the far end of the view, that an unlit material without shadows draws behind every surface. A source pastes `haylen_skydome3d_vertex` into its `surface_vertex` block and calls `haylen_skydome` from its vertex hook, which keeps the mesh centered on the eye of the camera at its own size, so the sky never comes closer as the camera moves, and reads the direction of the sky that each point shows with `haylen_sky_direction` in its surface hook. The library declares the variants of a sky, unlit in the views and in the G-buffer with its motion, which follows the turn of the camera alone. A sky in the views of two eyes that a pass of two views draws at once takes every variant of the views and of the G-buffer of their depth prepass again with `stereo`.
@include haylen/3d/surface3d.glsl

@block haylen_skydome3d_vertex
// Moves the mesh with the eye of the camera, so its origin always lies at the eye.
void haylen_skydome(inout HaylenVertex v) {
    v.world_position += v.eye - v.model[3].xyz;
}
@end

@block haylen_skydome3d_fragment
// The direction from the camera toward the point of the sky, of length 1.
vec3 haylen_sky_direction(HaylenFragment f) {
    return -f.view_direction;
}
@end

@variants surface3d [logdepth]
@variants surface3d (gbuffer) [motion] [logdepth]
@variants surface3d (stereo) [logdepth]
@variants surface3d (stereo) (gbuffer) [motion] [logdepth]
