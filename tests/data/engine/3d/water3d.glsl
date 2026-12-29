// The surface of water on the surface contract of `haylen/3d/surface3d.glsl`: a flat grid whose vertices the Gerstner waves of its material move, the same waves that `math::GerstnerWaves3D` gives the buoyancy of 3D physics, so what floats rides the waves it shows, with the normal of the waves at each vertex, ripples that scroll over them, foam on the sharp crests, the light that passes through it where the view draws transmission, a fade by the depth of the water over what lies under it for a soft material, so the shallows show their bed and the line where it meets a hull is soft, and no water inside the boxes that keep it out, such as the dry hold of a boat.
@include haylen/3d/surface3d.glsl

@block surface_vertex
// The waves: their count, the time of the waves in seconds and its value in the frame before, which `graphics3d.setWaves` writes from the time of the water of the physics, so what floats rides the waves that show, and two rows for each wave: its direction on the plane with its wave number and its frequency, then its amplitude in meters, how far it moves the water along its direction, its phase, and how much it lifts the normal at its crests. Then the cells of the grid that the waves move, which `water_grid` gives: the size in meters of a cell under the camera and how much it grows for each meter away from the camera. Then what pushes the water, which `graphics3d.setWaterPushers` writes: the place of each pusher on the plane, its radius in meters, 0 for none, and how deep the water sinks under it in meters.
layout(binding=1) uniform water3d_waves {
    vec4 water_count;
    vec4 water_waves[32];
    vec4 water_grid;
    vec4 water_pushers[8];
};

void haylen_vertex(inout HaylenVertex v) {
    vec2 rest = v.world_position.xz;
    vec3 moved = vec3(0.0);
    vec2 slope = vec2(0.0);
    float lift = 0.0;
    int count = clamp(int(water_count.x + 0.5), 0, 16);
    float time = v.previous ? water_count.z : water_count.y;
    float cell = water_grid.x + water_grid.y * distance(rest, v.eye.xz);
    for (int index = 0; index < count; ++index) {
        vec4 wave = water_waves[index * 2];
        vec4 shape = water_waves[index * 2 + 1];
        float angle = wave.z * dot(wave.xy, rest) - wave.w * time + shape.z;
        float sine = sin(angle);
        float cosine = cos(angle);

        // A grid follows a wave only with more than two cells along its length, so a wave fades out where the cells grow past a quarter of its length and is gone where they reach half of it, and a sea on cells that grow with the distance draws no false lines where its waves are finer than its cells.
        float shown = 1.0 - smoothstep(0.25, 0.5, cell * wave.z / 6.2831853);
        moved += shown * vec3(wave.x * shape.y * cosine, shape.x * sine, wave.y * shape.y * cosine);
        slope += shown * wave.xy * wave.z * shape.x * cosine;
        lift += shown * shape.w * sine;
    }

    // What pushes the water, such as a boat or a person who wades through it, sinks it under its middle and lifts it in a ring around it, where it foams.
    float stirred = 0.0;
    for (int index = 0; index < 8; ++index) {
        vec4 pusher = water_pushers[index];
        if (pusher.z > 0.0) {
            vec2 away = (rest - pusher.xy) / pusher.z;
            float reach = length(away);
            float sunk = exp(-2.0 * reach * reach);
            float past = (reach - 1.4) * 3.0;
            float ring = exp(-past * past);
            moved.y += pusher.w * (0.5 * ring - sunk);
            slope += away / max(reach, 1e-4) * pusher.w * (4.0 * reach * sunk - 3.0 * past * ring) / pusher.z;
            stirred = max(stirred, ring * clamp(pusher.w * 10.0, 0.0, 1.0));
        }
    }

    v.world_position += moved;
    v.world_normal = normalize(vec3(-slope.x, 1.0 - lift, -slope.y));
    v.custom0 = vec4(lift, rest, stirred);
}
@end

@block surface_fragment
// The look of the water: its color in linear light with its alpha, the color of its foam with the sharpness of the crests where the foam starts, which reaches the mean steepness of the waves where all their crests meet, its roughness, the strength of the ripples, their size in meters and their speed in meters per second, and the light that passes through it: its share, its thickness in meters and the distance in meters at which it keeps the share of its color. Then the boxes where the water never shows, such as the dry hold of a boat, which `graphics3d.setWaterExclusions` writes: their count, and three rows for each box that take a point of the world into the box, which spans -1 to 1 on each axis.
layout(binding=6) uniform water3d_material {
    vec4 water_color;
    vec4 water_foam;
    vec4 water_surface;
    vec4 water_transmission;
    vec4 water_exclusion_count;
    vec4 water_exclusions[24];
};

// A value of 0 to 1 that hashes a cell of the plane, the same on every graphics API.
float water3d_hash(vec2 cell) {
    vec3 seeded = fract(vec3(cell.xyx) * 0.1031);
    seeded += dot(seeded, seeded.yzx + 33.33);
    return fract((seeded.x + seeded.y) * seeded.z);
}

// Value noise of 0 to 1 that blends the hashes of the corners of its cell smoothly, which fades to its mean of 0.5 where a cell spans less than two pixels, so far foam never breaks into specks.
float water3d_noise(vec2 place) {
    vec2 cell = floor(place);
    vec2 inside = fract(place);
    vec2 blend = inside * inside * (3.0 - 2.0 * inside);
    float bottom = mix(water3d_hash(cell), water3d_hash(cell + vec2(1.0, 0.0)), blend.x);
    float top = mix(water3d_hash(cell + vec2(0.0, 1.0)), water3d_hash(cell + vec2(1.0, 1.0)), blend.x);
    float shown = 1.0 - smoothstep(0.25, 0.5, max(fwidth(place.x), fwidth(place.y)));
    return mix(0.5, mix(bottom, top, blend.y), shown);
}

// The water inside an exclusion is cut away in every pass, so a dry hold shows its floor through the waves around it.
float haylen_coverage(HaylenFragment f) {
    int exclusions = clamp(int(water_exclusion_count.x + 0.5), 0, 8);
    vec4 place = vec4(f.world_position, 1.0);
    float covered = 1.0;
    for (int index = 0; index < exclusions; ++index) {
        vec3 inside = vec3(dot(water_exclusions[index * 3], place), dot(water_exclusions[index * 3 + 1], place), dot(water_exclusions[index * 3 + 2], place));
        if (max(abs(inside.x), max(abs(inside.y), abs(inside.z))) < 1.0) {
            covered = 0.0;
        }
    }
    return covered;
}

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    // Two sets of ripples that scroll across each other tilt the normal of the waves. Each ripple fades out where its phase turns by more than half a radian from one pixel to the next and is gone at a radian, as a texture takes a smaller level of its mipmap, so the ripples of far water never break into false lines and specks.
    vec2 point = f.custom0.yz / max(water_surface.z, 1e-3);
    float travel = f.time * water_surface.w / max(water_surface.z, 1e-3);
    vec4 phases = vec4(point.x * 1.7 + travel, point.y * 2.3 - travel * 0.8, (point.x + point.y) * 3.1 - travel * 1.3, (point.x - point.y) * 2.7 + travel * 1.1);
    vec4 ripples = cos(phases) * (1.0 - smoothstep(vec4(0.5), vec4(1.0), fwidth(phases)));
    vec2 first = ripples.xy;
    vec2 second = ripples.zw;
    vec2 ripple = (first + second * 0.5) * water_surface.y;
    s.normal = normalize(f.face_normal + vec3(ripple.x, 0.0, ripple.y));

    // The foam covers only the crests whose sharpness passes where the foam starts, so a swell whose crests stay under that sharpness never foams. Two octaves of noise that drift with the ripples set where the foam of a crest breaks off, and a sharper crest covers more of its noise, so its foam grows from a few flecks to whole whitecaps. The edge of each patch fades over one pixel at any distance, and a finer noise thins the foam inside it into streaks, so it never shows as a smooth smear, a flat sheet or a pattern of straight lines.
    float coverage = max(smoothstep(water_foam.w, water_foam.w + 0.12, f.custom0.x), f.custom0.w * 0.6);
    vec2 drift = vec2(travel, -travel * 0.6);
    float breakup = water3d_noise(point * 2.0 + drift) * 0.65 + water3d_noise(point * 5.3 - drift * 1.7) * 0.35;
    float edge = coverage * 1.2 - 0.1 - breakup;
    float patches = clamp(edge / max(fwidth(edge), 1e-4) + 0.5, 0.0, 1.0);
    float streaks = water3d_noise(point * 11.0 + drift * 2.3);
    float foam = patches * mix(0.7, 1.0, streaks);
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

// Water takes the normals of its grid, draws with the variants of `additive` when it blends or transmits in a view whose camera clears only its depth, and the shadows of its lights with their soft filters, blends or transmits the light behind it, fades by the depth of the water over what lies under it when its material is soft, and draws in the revealage of weighted transparency, the G-buffer when it is opaque, the mask of outlines and the shadow maps with the moments of the variance filters, and casts into the transmittance map of the shadows when it blends or transmits. Water in the views of two eyes that a pass of two views draws at once takes every variant of the views, soft, transmissive and `additive` ones among them, the G-buffer of their depth prepass, the revealage, the mask of their outlines and the casters of their planar shadows again with `stereo`.
@variants surface3d (coverage) (lit) (normal) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [soft] [logdepth]
@variants surface3d (coverage) (lit) (normal) (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth]
@variants surface3d (additive) (coverage) (lit) (normal) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [soft] [logdepth]
@variants surface3d (additive) (coverage) (lit) (normal) (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth]
@variants surface3d (coverage) (reveal) (normal) [logdepth]
@variants surface3d (coverage) (gbuffer) (normal) [motion] [logdepth]
@variants surface3d (coverage) (caster) [depthmoments]
@variants surface3d (coverage) (caster) (transmittance)
@variants surface3d (coverage) (outline) (normal) [logdepth]
@variants surface3d (stereo) (coverage) (lit) (normal) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [soft] [logdepth]
@variants surface3d (stereo) (coverage) (gbuffer) (normal) [motion] [logdepth]
@variants surface3d (stereo) (coverage) (caster)
@variants surface3d (stereo) (coverage) (outline) (normal) [logdepth]
@variants surface3d (stereo) (coverage) (lit) (normal) (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth]
@variants surface3d (stereo) (additive) (coverage) (lit) (normal) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [soft] [logdepth]
@variants surface3d (stereo) (additive) (coverage) (lit) (normal) (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth]
@variants surface3d (stereo) (coverage) (reveal) (normal) [logdepth]
