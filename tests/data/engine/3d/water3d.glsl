// The surface of water on the surface contract of `haylen/surface3d.glsl`: a flat grid whose vertices the Gerstner waves of its material move, the same waves that `math::GerstnerWaves3D` gives the buoyancy of 3D physics, so what floats rides the waves it shows, with the normal of the waves at each vertex, ripples that scroll over them, foam on the sharp crests, and the light that passes through it where the view draws transmission.
@include haylen/surface3d.glsl

@block surface_vertex
// The waves: their count, the time of the waves in seconds and its value in the frame before, which `graphics3d.setWaves` writes from the time of the water of the physics, so what floats rides the waves that show, and two rows for each wave: its direction on the plane with its wave number and its frequency, then its amplitude in meters, how far it moves the water along its direction, its phase, and how much it lifts the normal at its crests.
layout(binding=1) uniform water3d_waves {
    vec4 water_count;
    vec4 water_waves[32];
};

void haylen_vertex(inout HaylenVertex v) {
    vec2 rest = v.world_position.xz;
    vec3 moved = vec3(0.0);
    vec2 slope = vec2(0.0);
    float lift = 0.0;
    int count = clamp(int(water_count.x + 0.5), 0, 16);
    float time = v.previous ? water_count.z : water_count.y;
    for (int index = 0; index < count; ++index) {
        vec4 wave = water_waves[index * 2];
        vec4 shape = water_waves[index * 2 + 1];
        float angle = wave.z * dot(wave.xy, rest) - wave.w * time + shape.z;
        float sine = sin(angle);
        float cosine = cos(angle);
        moved += vec3(wave.x * shape.y * cosine, shape.x * sine, wave.y * shape.y * cosine);
        slope += wave.xy * wave.z * shape.x * cosine;
        lift += shape.w * sine;
    }

    v.world_position += moved;
    v.world_normal = normalize(vec3(-slope.x, 1.0 - lift, -slope.y));
    v.custom0 = vec4(lift, rest, 0.0);
}
@end

@block surface_fragment
// The look of the water: its color in linear light with its alpha, the color of its foam with the lift of the crests where the foam starts, its roughness, the strength of the ripples, their size in meters and their speed in meters per second, and the light that passes through it: its share, its thickness in meters and the distance in meters at which it keeps the share of its color.
layout(binding=6) uniform water3d_material {
    vec4 water_color;
    vec4 water_foam;
    vec4 water_surface;
    vec4 water_transmission;
};

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    // Two sets of ripples that scroll across each other tilt the normal of the waves.
    vec2 point = f.custom0.yz / max(water_surface.z, 1e-3);
    float travel = f.time * water_surface.w / max(water_surface.z, 1e-3);
    vec2 first = vec2(cos(point.x * 1.7 + travel), cos(point.y * 2.3 - travel * 0.8));
    vec2 second = vec2(cos((point.x + point.y) * 3.1 - travel * 1.3), cos((point.x - point.y) * 2.7 + travel * 1.1));
    vec2 ripple = (first + second * 0.5) * water_surface.y;
    s.normal = normalize(f.face_normal + vec3(ripple.x, 0.0, ripple.y));

    // The ripples break the foam of the crests into streaks that drift with them, so it never shows as a smooth smear across a crest.
    float streaks = (first.x * first.y + second.x * second.y) * 0.15;
    float foam = smoothstep(water_foam.w, water_foam.w + 0.08, f.custom0.x + streaks);
    s.base_color = mix(water_color.rgb, water_foam.rgb, foam);
    s.alpha = mix(water_color.a, 1.0, foam);
    s.roughness = mix(water_surface.x, 0.8, foam);
    s.transmission = water_transmission.x * (1.0 - foam);
    s.ior = 1.333;
    s.thickness = water_transmission.y;
    s.attenuation_color = water_color.rgb;
    s.attenuation = 1.0 / max(water_transmission.z, 1e-3);
}
@end

// Water takes the normals of its grid and the shadows of its lights with their soft filters, blends or transmits the light behind it, and draws in the revealage of weighted transparency, the G-buffer when it is opaque, and the shadow maps with the moments of the variance filters.
@variants surface3d (lit) (normal) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth]
@variants surface3d (lit) (normal) (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth]
@variants surface3d (reveal) (normal) [logdepth]
@variants surface3d (gbuffer) (normal) [motion] [logdepth]
@variants surface3d (caster) [moments]
