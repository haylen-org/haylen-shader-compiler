// The surface of water on the surface contract of `haylen/surface3d.glsl`: a flat grid whose vertices the Gerstner waves of its material move, the same waves that `math::GerstnerWaves3D` gives the buoyancy of 3D physics, so what floats rides the waves it shows, with the normal of the waves at each vertex, ripples that scroll over them, foam on the sharp crests, the light that passes through it where the view draws transmission, a fade by the depth of the water over what lies under it for a soft material, so the shallows show their bed and the line where it meets a hull is soft, and no water inside the boxes that keep it out, such as the dry hold of a boat.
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
// The look of the water: its color in linear light with its alpha, the color of its foam with the lift of the crests where the foam starts, its roughness, the strength of the ripples, their size in meters and their speed in meters per second, and the light that passes through it: its share, its thickness in meters and the distance in meters at which it keeps the share of its color. Then the boxes where the water never shows, such as the dry hold of a boat, which `graphics3d.setWaterExclusions` writes: their count, and three rows for each box that take a point of the world into the box, which spans -1 to 1 on each axis.
layout(binding=6) uniform water3d_material {
    vec4 water_color;
    vec4 water_foam;
    vec4 water_surface;
    vec4 water_transmission;
    vec4 water_exclusion_count;
    vec4 water_exclusions[24];
};

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    // The water inside an exclusion is cut away in every pass, so a dry hold shows its floor through the waves around it.
    int exclusions = clamp(int(water_exclusion_count.x + 0.5), 0, 8);
    vec4 place = vec4(f.world_position, 1.0);
    for (int index = 0; index < exclusions; ++index) {
        vec3 inside = vec3(dot(water_exclusions[index * 3], place), dot(water_exclusions[index * 3 + 1], place), dot(water_exclusions[index * 3 + 2], place));
        if (max(abs(inside.x), max(abs(inside.y), abs(inside.z))) < 1.0) {
            discard;
        }
    }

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
    s.refraction = kHaylenRefractionPlanar;
    s.thickness = water_transmission.y;
    s.attenuation_color = water_color.rgb;
    s.attenuation = 1.0 / max(water_transmission.z, 1e-3);
}
@end

// Water takes the normals of its grid and the shadows of its lights with their soft filters, blends or transmits the light behind it, fades by the depth of the water over what lies under it when its material is soft, and draws in the revealage of weighted transparency, the G-buffer when it is opaque, the mask of outlines and the shadow maps with the moments of the variance filters, and casts into the transmittance map of the shadows when it blends or transmits.
@variants surface3d (lit) (normal) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [soft] [logdepth]
@variants surface3d (lit) (normal) (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth]
@variants surface3d (reveal) (normal) [logdepth]
@variants surface3d (gbuffer) (normal) [motion] [logdepth]
@variants surface3d (caster) [moments]
@variants surface3d (caster) (transmittance)
@variants surface3d (outline) (normal) [logdepth]
