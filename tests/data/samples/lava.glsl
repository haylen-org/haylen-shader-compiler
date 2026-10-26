// A surface of 3D for test G3D-026: lava whose crust drifts over glowing cracks and whose surface heaves slowly, on the surface contract of the engine.
@include haylen/3d/surface3d.glsl

@block surface_vertex
// How far the surface heaves in meters and how fast, in waves per second.
layout(binding=1) uniform lava_motion {
    vec4 lava_heave;
};

void haylen_vertex(inout HaylenVertex v) {
    float wave = sin(v.world_position.x * 1.7 + v.time * lava_heave.y * 6.2831853) * cos(v.world_position.z * 1.3 - v.time * lava_heave.y * 4.0);
    v.world_position += v.world_normal * wave * lava_heave.x;
}
@end

@block surface_fragment
// The glow of the cracks in linear light with its strength, and the drift of the crust in meters per second with the size of its cells in meters.
layout(binding=6) uniform lava_material {
    vec4 lava_glow;
    vec4 lava_flow;
};

// How far a point lies from the border between the two plates of crust nearest to it, which is small along the cracks between the plates.
float lava_border(vec2 point) {
    vec2 cell = floor(point);
    vec2 inner = fract(point);
    float nearest = 8.0;
    float second = 8.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 corner = vec2(float(x), float(y));
            vec2 seed = fract(sin(vec2(dot(cell + corner, vec2(127.1, 311.7)), dot(cell + corner, vec2(269.5, 183.3)))) * 43758.5453);
            float reach = length(corner + seed - inner);
            second = min(second, max(reach, nearest));
            nearest = min(nearest, reach);
        }
    }
    return second - nearest;
}

// The cracks glow brightest along their middle and fade into the dark crust a little way into each plate.
void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    vec2 point = (f.world_position.xz + f.world_position.y * 0.5 + lava_flow.xy * f.time) / max(lava_flow.z, 0.05);
    float border = lava_border(point);
    float crack = 1.0 - smoothstep(0.03, 0.12, border);
    float heat = 1.0 - smoothstep(0.0, 0.35, border);
    s.base_color = mix(vec3(0.05, 0.04, 0.04), vec3(0.35, 0.07, 0.02), heat);
    s.roughness = mix(0.9, 0.4, crack);
    s.emission = lava_glow.rgb * lava_glow.a * (crack + 0.15 * heat * heat);
}
@end

// Lava takes the normals of its mesh in the views, the G-buffer and the shadow maps.
@variants surface3d (lit) (normal) [shadows] [occlusion] [logdepth]
@variants surface3d (gbuffer) (normal) [motion] [logdepth]
@variants surface3d (caster)
