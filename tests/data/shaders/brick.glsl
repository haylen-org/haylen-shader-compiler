// A surface with a hook in each stage, which takes the variants of its library, and an attribute that it reads by name, although only some of them take it.
@include library/color.glsl
@include library/surface.glsl
@switch bumpy BRICK_BUMPY

@block surface_vertex
void move_vertex(inout vec3 place, float time) {
    place.y += 0.1 * sin(time + place.x);
}
@end

@block surface_fragment
@property mortar color group="Look"
@property roughness range=0,1
@property bumps unit="m"
@property rows range=1,64
layout(binding=2) uniform brick_material {
    vec4 mortar;
    vec2 repeat;
    float roughness;
    float bumps;
    int rows;
};
layout(binding=1) uniform texture2D brick_texture;
layout(binding=1) uniform sampler brick_sampler;

void shade(inout Surface surface) {
#if defined(SURFACE_UV) || defined(SURFACE_MASK)
    vec2 place = uv * repeat;
#else
    vec2 place = world_position.xz * repeat;
#endif
    vec4 texel = texture(sampler2D(brick_texture, brick_sampler), place);
    float row = mod(floor(place.y * float(rows)), 2.0);
    surface.base_color = mix(mortar.rgb, to_linear(texel.rgb), smoothstep(0.0, 0.1, fract(place.x + 0.5 * row)));
    surface.alpha = texel.a;
    surface.roughness = roughness;
    if (BRICK_BUMPY) {
        surface.roughness += bumps * row;
    }
}
@end
