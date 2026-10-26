// The surface of particles on the surface contract of `haylen/surface3d.glsl`: each copy of a batch of a quad is one particle, which turns to face the camera at the origin of its copy, sized and turned around the line of sight by the first axis of its matrix, and tinted by the tint of its copy. Its color is its texture times its tint, part of its light adds to what lies behind it, and a soft material fades it where it meets the ground. The quad of `particles3d.newQuadMesh` runs from -0.5 to 0.5 along x and y.
@include haylen/surface3d.glsl

@block surface_vertex
void haylen_vertex(inout HaylenVertex v) {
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

@block surface_fragment
// The material of the particles: the color that multiplies the texture in linear light, then the share of their light that adds to what lies behind them, and 1 when the texture holds sRGB values that the sampler does not decode.
layout(binding=6) uniform particle3d_material {
    vec4 particle_color;
    vec4 particle_settings;
};

layout(binding=0) uniform texture2D particle_texture;
layout(binding=0) uniform sampler particle_sampler;

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    vec4 texel = texture(sampler2D(particle_texture, particle_sampler), f.uv);
    if (particle_settings.y > 0.5) {
        texel.rgb = haylen_decode_srgb(texel.rgb);
    }
    vec4 color = particle_color * texel;
    s.base_color = color.rgb;
    s.alpha = color.a;
    s.roughness = 1.0;
    s.additive = particle_settings.x;
}
@end

// Particles draw lit or unlit, soft or with hard edges, in the views with the soft filters of the shadows of their lights, the revealage of weighted transparency, the mask of outlines and the shadow maps with the moments of the variance filters, and blended particles cast into the transmittance map of the shadows.
@variants surface3d (lit) (normal) (uv) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [soft] [logdepth]
@variants surface3d (uv) [soft] [logdepth]
@variants surface3d (reveal) (uv) [logdepth]
@variants surface3d (caster) (uv) [mask] [moments]
@variants surface3d (caster) (transmittance) (uv)
@variants surface3d (outline) (uv) [mask] [logdepth]
