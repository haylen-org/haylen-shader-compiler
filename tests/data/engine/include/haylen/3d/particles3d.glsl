// The particle contract of 3D on the surface contract of `haylen/3d/surface3d.glsl`, which the particles of the engine and the surface shaders of particles of an app or a plugin include: each copy of a batch of a quad is one particle, which turns to face the camera at the origin of its copy, sized and turned around the line of sight by the first axis of its matrix, and tinted by the tint of its copy. A source pastes `haylen_particle3d_vertex` into its `surface_vertex` block, calls `haylen_particle_billboard` from its vertex hook and gives each point its color and its additive share in its surface hook, and the library declares the variants of particles, lit or unlit, soft or with hard edges, in the views with the soft filters of the shadows of their lights, the revealage of weighted transparency, the mask of outlines and the shadow maps with the moments of the variance filters, while blended particles cast into the transmittance map of the shadows and draw with the variants of `additive` in a view whose camera clears only its depth. Particles in the views of two eyes that a pass of two views draws at once take every variant of the views, soft and `additive` ones among them, of the revealage, of the mask of their outlines and of the casters of their planar shadows again with `stereo`. The quad of `particles3d.newQuadMesh` runs from -0.5 to 0.5 along x and y.
@include haylen/3d/surface3d.glsl

@block haylen_particle3d_vertex
// Places a corner of the quad of a particle across the line of sight and turns its normal toward the camera, with texture coordinates from 0 to 1 that run down the quad.
void haylen_particle_billboard(inout HaylenVertex v) {
    vec3 center = v.model[3].xyz;
    vec2 axis = v.model[0].xy;
    float size = length(v.model[0].xyz);
    vec2 turn = size > 0.0 ? axis / size : vec2(1.0, 0.0);
    vec2 corner = v.object_position.xy * size;
    vec2 turned = vec2(turn.x * corner.x - turn.y * corner.y, turn.y * corner.x + turn.x * corner.y);
    v.world_position = center + v.right * turned.x + v.up * turned.y;
    vec3 toward = v.eye - center;
    v.world_normal = dot(toward, toward) > 1e-8 ? normalize(toward) : cross(v.right, v.up);
    v.uv = v.object_position.xy * vec2(1.0, -1.0) + 0.5;
}
@end

@variants surface3d (lit) (normal) (uv) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [soft] [logdepth]
@variants surface3d (uv) [soft] [logdepth]
@variants surface3d (additive) (lit) (normal) (uv) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [soft] [logdepth]
@variants surface3d (additive) (uv) [soft] [logdepth]
@variants surface3d (reveal) (uv) [logdepth]
@variants surface3d (caster) (uv) [mask] [depthmoments]
@variants surface3d (caster) (transmittance) (uv)
@variants surface3d (outline) (uv) [mask] [logdepth]
@variants surface3d (stereo) (lit) (normal) (uv) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [soft] [logdepth]
@variants surface3d (stereo) (uv) [soft] [logdepth]
@variants surface3d (stereo) (caster) (uv) [mask]
@variants surface3d (stereo) (outline) (uv) [mask] [logdepth]
@variants surface3d (stereo) (additive) (lit) (normal) (uv) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [soft] [logdepth]
@variants surface3d (stereo) (additive) (uv) [soft] [logdepth]
@variants surface3d (stereo) (reveal) (uv) [logdepth]
