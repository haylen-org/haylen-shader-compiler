// The ready materials of light on the surface contract of `haylen/3d/surface3d.glsl`, holograms and energy shields, which no light of the view reaches: a rim that glows where the surface turns away from the camera, lines that scan across it, bands that jump to the side, a flicker, a net of hexagons, rings that spread from the points that were hit and a line of light where a soft material meets the surfaces behind it.
@include haylen/3d/surface3d.glsl

// A value of 0 to 1 that hashes a cell, the same on every graphics API.
@block energy3d_noise
float energy3d_hash(vec2 cell) {
    vec3 seeded = fract(vec3(cell.xyx) * 0.1031);
    seeded += dot(seeded, seeded.yzx + 33.33);
    return fract((seeded.x + seeded.y) * seeded.z);
}
@end

@block surface_vertex
@include_block energy3d_noise

// How far a band jumps to the side in meters, the height of a band in meters and how many times it may jump each second.
layout(binding=1) uniform energy3d_motion {
    float jitter_distance;
    float jitter_height;
    float jitter_speed;
};

void haylen_vertex(inout HaylenVertex v) {
    v.custom0 = vec4(v.object_position, 0.0);
    if (jitter_distance > 0.0) {
        float band = floor(v.world_position.y / max(jitter_height, 1e-3));
        float beat = floor(v.time * jitter_speed);
        float jump = energy3d_hash(vec2(band, beat));
        v.world_position += v.right * jitter_distance * (energy3d_hash(vec2(beat, band + 13.0)) * 2.0 - 1.0) * step(0.85, jump);
    }
}
@end

@block surface_fragment
@include_block energy3d_noise

// The light: its color in linear light with its strength, the share of it that the surface shows head-on, the strength and the power of its rim, and the share that adds to what lies behind it instead of covering it. The lines: their distance in meters in the world, their strength and their speed in meters per second, and how much the light flickers. The net: the size of a hexagon in meters and its strength. Then how far from the surfaces behind it a soft material glows in meters with the strength of that glow, the color of a hit, how fast its ring spreads in meters per second and how many seconds it lasts, and the points of the last 8 hits in the space of the mesh, each with the time of the world in seconds when it came, 0 for none.
layout(binding=6) uniform energy3d_material {
    vec4 energy_color;
    float energy_fill;
    float energy_rim;
    float energy_rim_power;
    float energy_additive;
    float line_size;
    float line_strength;
    float line_speed;
    float energy_flicker;
    float net_size;
    float net_strength;
    float contact_width;
    float contact_strength;
    vec3 hit_color;
    float hit_speed;
    float hit_duration;
    vec4 hit_points[8];
};

// The distance from a point to the border of its hexagon, 0 on the border, in hexagons that are 1 wide.
float energy3d_border(vec2 place) {
    vec2 pitch = vec2(1.0, 1.7320508);
    vec2 first = mod(place, pitch) - pitch * 0.5;
    vec2 second = mod(place - pitch * 0.5, pitch) - pitch * 0.5;
    vec2 inside = abs(dot(first, first) < dot(second, second) ? first : second);
    return 0.5 - max(dot(inside, vec2(0.5, 0.8660254)), inside.x);
}

float energy3d_net(vec2 place, float footprint) {
    float line = 1.0 - smoothstep(0.03, 0.05 + footprint, energy3d_border(place));
    return mix(line, 0.12, smoothstep(0.2, 0.5, footprint));
}

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    vec3 place = f.custom0.xyz;
    vec3 across = dFdx(place);
    vec3 down = dFdy(place);
    float span = max(length(across), length(down));
    float rows = f.world_position.y / max(line_size, 1e-4) - f.time * line_speed / max(line_size, 1e-4);
    float row_span = fwidth(f.world_position.y) / max(line_size, 1e-4);

    float turned = 1.0 - clamp(abs(dot(f.face_normal, f.view_direction)), 0.0, 1.0);
    float light = energy_fill + energy_rim * pow(turned, max(energy_rim_power, 1e-3));

    // The lines fade to their mean before they grow finer than two pixels, so a far hologram never shows false bands.
    if (line_strength > 0.0) {
        float scan = mix(0.5 + 0.5 * cos(6.2831853 * rows), 0.5, smoothstep(0.25, 0.5, row_span));
        light *= mix(1.0, scan, clamp(line_strength, 0.0, 1.0));
    }

    // The net lies on the three planes of the mesh, each as strong as the face turns to it, so a ball shows no seam.
    if (net_strength > 0.0) {
        float size = max(net_size, 1e-4);
        vec3 facing = abs(cross(across, down));
        vec3 weights = facing * facing;
        weights *= weights;
        weights /= max(weights.x + weights.y + weights.z, 1e-30);
        float footprint = span / size;
        float net = energy3d_net(place.zy / size, footprint) * weights.x + energy3d_net(place.xz / size, footprint) * weights.y + energy3d_net(place.xy / size, footprint) * weights.z;
        light += net * net_strength * (0.25 + 0.75 * turned);
    }

    float flicker = energy3d_hash(vec2(floor(f.time * 17.0), 3.0));
    light *= 1.0 - clamp(energy_flicker, 0.0, 1.0) * flicker;

    // Each hit starts a ring that spreads over the shield and leaves a glow that fades behind it.
    float struck = 0.0;
    for (int index = 0; index < 8; ++index) {
        vec4 hit = hit_points[index];
        float age = f.time - hit.w;
        if (hit.w > 0.0 && age >= 0.0 && age < hit_duration) {
            float faded = 1.0 - age / hit_duration;
            float reach = distance(place, hit.xyz);
            float ring = reach - age * hit_speed;
            float width = max(hit_speed * 0.08, 1e-3);
            struck += faded * (exp(-ring * ring / (width * width)) + 0.5 * exp(-reach * reach / (4.0 * width * width)) * faded);
        }
    }

    vec3 color = energy_color.rgb * light;
#ifdef HAYLEN_SOFT
    float behind = haylen_scene_distance();
    float gap = behind > 0.0 ? behind - f.view_depth : contact_width;
    float contact = contact_strength * (1.0 - smoothstep(0.0, max(contact_width, 1e-4), gap));
    color += energy_color.rgb * contact;
    light += contact;
#endif
    color += hit_color * struck;
    light += struck;

    // The light holds its brightness apart from how much it covers, so a bright rim blooms in a view of high dynamic range.
    float shown = clamp(light, 0.0, 1.0);
    s.base_color = color / max(shown, 1e-4);
    s.alpha = shown * energy_color.a;
    s.additive = energy_additive;
    s.roughness = 1.0;
}
@end

// A material of light is unlit and blended, skinned or not, with or without normals, soft where it meets the surfaces behind it, in the views whose camera clears only its depth, the revealage of weighted transparency, the mask of outlines and the shadow maps, and again in the passes that draw the views of two eyes at once.
@variants surface3d [normal] [soft] [logdepth] [skin]
@variants surface3d (additive) [normal] [soft] [logdepth] [skin]
@variants surface3d (reveal) [normal] [logdepth] [skin]
@variants surface3d (outline) [normal] [logdepth] [skin]
@variants surface3d (caster) [depthmoments] [skin|preskinned]
@variants surface3d (caster) (transmittance) [skin]
@variants surface3d (stereo) [normal] [soft] [logdepth] [skin]
@variants surface3d (stereo) (additive) [normal] [soft] [logdepth] [skin]
@variants surface3d (stereo) (reveal) [normal] [logdepth] [skin]
@variants surface3d (stereo) (outline) [normal] [logdepth] [skin]
@variants surface3d (stereo) (caster) [skin]
