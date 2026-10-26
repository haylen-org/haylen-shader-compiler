// The surface of particles on the particle contract of `haylen/3d/particles3d.glsl`, which turns each particle to face the camera and declares the variants of particles. Its color is its texture times its tint, part of its light adds to what lies behind it, and a soft material fades it where it meets the ground.
@include haylen/3d/particles3d.glsl

@block surface_vertex
@include_block haylen_particle3d_vertex

void haylen_vertex(inout HaylenVertex v) {
    haylen_particle_billboard(v);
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

