// A surface that takes variants of its own instead of those of its library.
@include library/color.glsl
@include library/surface.glsl

@block surface_vertex
void move_vertex(inout vec3 place, float time) {
    place *= 1000.0;
}
@end

@block surface_fragment
layout(binding=1) uniform textureCube sky_texture;
layout(binding=1) uniform sampler sky_sampler;

void shade(inout Surface surface) {
    vec3 toward = reflect(normalize(world_position.xyz - eye.xyz), surface.normal);
    surface.base_color = textureLod(samplerCube(sky_texture, sky_sampler), refract(toward, surface.normal, 0.75), 2.0).rgb;
}
@end

@variants surface [stereo]
