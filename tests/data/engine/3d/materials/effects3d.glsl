// The ready materials that the lights of a view reach, on the surface contract of `haylen/3d/surface3d.glsl`: a base surface with a color, a texture, a roughness and a metallic share, or one of the patterns that need no texture, checker, wood, marble, brick, lava and the color maps of data, and over it the effects that an app mixes as it likes, a dissolve with a glowing edge, a cut by a plane, an opening around what a camera follows and the water of the rain. An effect whose amount is 0 costs one comparison, and each pattern and each effect fades its details out before they grow smaller than a pixel.
@include haylen/3d/surface3d.glsl

@block surface_vertex
// A pattern and the noise of a dissolve lie in the space of the mesh, so they stay on a surface that moves or bends, and the color map of data may read the custom data of the instance.
void haylen_vertex(inout HaylenVertex v) {
    v.custom0 = vec4(v.object_position, v.custom_data.x);
}
@end

@block surface_fragment
// The base surface: its color in linear light with its alpha, the light it gives off, its roughness, its metallic share and 1 when its texture holds sRGB values that the sampler does not decode. The pattern: which one, 0 for none, the space it lies in, 0 for the mesh, 1 for the world and 2 for the texture coordinates, its two colors, its size in meters, the width of its joints, veins or cracks, its relief in meters, how far it bends, how much its pieces differ, its speed in meters per second and the strength of its glow. The color map of data: its colors, where its value comes from, the values of its two ends and its number of flat steps, 0 for a smooth map. The dissolve, the cut, the opening and the water take their numbers as the guide of the materials lists them.
layout(binding=6) uniform effects3d_material {
    vec4 surface_color;
    vec3 surface_emission;
    float surface_roughness;
    float surface_metallic;
    float surface_texture_encoded;
    float pattern_kind;
    float pattern_space;
    vec3 pattern_first;
    float pattern_gap;
    vec3 pattern_second;
    float pattern_relief;
    vec3 pattern_size;
    float pattern_turbulence;
    float pattern_variation;
    float pattern_speed;
    float pattern_glow;
    float color_map;
    vec2 color_map_range;
    float color_map_source;
    float color_map_steps;
    vec3 dissolve_edge_color;
    float dissolve_amount;
    float dissolve_size;
    float dissolve_edge_width;
    float cut_space;
    float cut_edge_width;
    vec4 cut_plane;
    vec4 cut_inside_color;
    vec3 cut_edge_color;
    float see_through_feather;
    float wet_amount;
    float wet_follows_weather;
    float wet_puddles;
    float wet_puddle_size;
    float wet_rain;
};

#ifdef HAYLEN_UV
layout(binding=0) uniform texture2D surface_texture;
layout(binding=0) uniform sampler surface_sampler;
#endif

#ifndef HAYLEN_CASTER
// What the camera of the view looks for behind the surface, its center in the world with the radius of the opening in meters, 0 for none.
layout(binding=7) uniform view_see_through {
    vec4 see_through_target;
};
#endif

#if !defined(HAYLEN_CASTER) && !defined(HAYLEN_OUTLINE)
#define EFFECTS3D_LOOK

// The weather of the scene, each from 0 to 1: how wet the surfaces are, how much of the ground the puddles cover and how hard it rains.
layout(binding=1) uniform scene_weather {
    float weather_wetness;
    float weather_puddles;
    float weather_rain;
};
#endif

const float kEffects3DTau = 6.2831853;

// Three values of 0 to 1 that hash a cell, the same on every graphics API.
vec3 effects3d_hash(vec3 cell) {
    vec3 seeded = fract(cell * vec3(0.1031, 0.1030, 0.0973));
    seeded += dot(seeded, seeded.yxz + 33.33);
    return fract((seeded.xxy + seeded.yxx) * seeded.zyx);
}

// Value noise of 0 to 1, which fades to its mean of 0.5 where a pixel spans half a cell, for the count of cells that a pixel spans.
float effects3d_noise(vec3 place, float footprint) {
    vec3 cell = floor(place);
    vec3 inside = fract(place);
    vec3 blend = inside * inside * (3.0 - 2.0 * inside);
    vec2 step_to = vec2(0.0, 1.0);
    float near_bottom = mix(effects3d_hash(cell).x, effects3d_hash(cell + step_to.yxx).x, blend.x);
    float near_top = mix(effects3d_hash(cell + step_to.xyx).x, effects3d_hash(cell + step_to.yyx).x, blend.x);
    float far_bottom = mix(effects3d_hash(cell + step_to.xxy).x, effects3d_hash(cell + step_to.yxy).x, blend.x);
    float far_top = mix(effects3d_hash(cell + step_to.xyy).x, effects3d_hash(cell + step_to.yyy).x, blend.x);
    float value = mix(mix(near_bottom, near_top, blend.y), mix(far_bottom, far_top, blend.y), blend.z);
    return mix(value, 0.5, smoothstep(0.25, 0.5, footprint));
}

// Three octaves of the noise.
float effects3d_layers(vec3 place, float footprint) {
    float value = effects3d_noise(place, footprint) * 0.5714;
    value += effects3d_noise(place * 2.03 + 17.1, footprint * 2.03) * 0.2857;
    value += effects3d_noise(place * 4.11 + 41.7, footprint * 4.11) * 0.1429;
    return value;
}

// The share of a pixel that lies on the inner side of an edge, from the distance to it in any unit and how much of that unit the pixel spans.
float effects3d_edge(float distance_inside, float footprint) {
    return clamp(distance_inside / max(footprint, 1e-6) + 0.5, 0.0, 1.0);
}

#ifdef EFFECTS3D_LOOK
// The colors of a value of 0 to 1: a rainbow from blue to red, cool to warm through gray, the glow of a black body and a gray scale.
vec3 effects3d_color_map(float value) {
    vec3 color = vec3(value);
    if (color_map < 0.5) {
        color = clamp(vec3(4.0 * value - 2.0, min(4.0 * value, 4.0 - 4.0 * value), 2.0 - 4.0 * value), 0.0, 1.0);
    } else if (color_map < 1.5) {
        vec3 middle = vec3(0.865);
        color = value < 0.5 ? mix(vec3(0.23, 0.30, 0.75), middle, value * 2.0) : mix(middle, vec3(0.71, 0.02, 0.15), value * 2.0 - 1.0);
    } else if (color_map < 2.5) {
        color = clamp(3.0 * value - vec3(0.0, 1.0, 2.0), 0.0, 1.0);
    }
    return haylen_decode_srgb(color);
}

// Draws the pattern into the surface: a checker of cells, the rings and the grain of wood around the y axis, the veins of marble, a wall of bricks that lies on the plane its face turns to, or a crust of lava with glowing cracks.
void effects3d_pattern(HaylenFragment f, vec3 object_place, vec3 texel, inout HaylenSurface s) {
    vec3 place = pattern_space < 0.5 ? object_place : pattern_space < 1.5 ? f.world_position : vec3(f.uv, 0.0);
    vec3 across = dFdx(place);
    vec3 down = dFdy(place);
    vec3 spread = abs(across) + abs(down);
    float span = max(length(across), length(down));
    vec3 size = max(pattern_size, vec3(1e-4));

    // The plane of the face in the space of the pattern, which points out of the surface on every graphics API.
    vec3 facing = cross(across, down);
    facing = facing / max(length(facing), 1e-20);
    facing *= dot(cross(dFdx(f.world_position), dFdy(f.world_position)), f.view_direction) < 0.0 ? -1.0 : 1.0;

    float height = 0.0;
    if (pattern_kind < 1.5) {
        // A face that lies on the border of two layers of cells shows the layer inside it, and the box filter of the cells turns far ones gray instead of into false lines.
        vec3 cells = place / size - facing * 0.25;
        vec3 width = max(spread / size, vec3(1e-4));
        vec3 sides = 2.0 * (abs(fract((cells - 0.5 * width) * 0.5) - 0.5) - abs(fract((cells + 0.5 * width) * 0.5) - 0.5)) / width;
        s.base_color *= mix(pattern_first, pattern_second, 0.5 - 0.5 * sides.x * sides.y * sides.z);
    } else if (pattern_kind < 2.5) {
        float footprint = span / size.x;
        vec3 bend = vec3(effects3d_layers(place / size.x * 0.35, footprint * 0.35), 0.0, effects3d_layers(place / size.x * 0.35 + 9.7, footprint * 0.35)) - 0.5;
        float ring = fract(length(place.xz / size.x + bend.xz * pattern_turbulence));
        float late = smoothstep(0.1, 0.8, ring) * (1.0 - smoothstep(0.88, 1.0, ring));
        late = mix(late, 0.42, smoothstep(0.2, 0.6, footprint));
        float grain = effects3d_noise(place / size.x * vec3(14.0, 0.7, 14.0), footprint * 14.0);
        s.base_color *= mix(pattern_first, pattern_second, late) * mix(1.0, 0.7 + 0.6 * grain, pattern_variation);
        s.roughness = clamp(s.roughness + (late - 0.5) * 0.15, 0.0, 1.0);
        height = -grain * pattern_relief;
    } else if (pattern_kind < 3.5) {
        float footprint = span / size.x;
        float clouds = effects3d_layers(place / size.x, footprint);
        float bands = dot(place / size.x, vec3(0.6, 0.7, 0.4)) + (clouds - 0.5) * 2.0 * pattern_turbulence;
        float vein = abs(fract(bands) - 0.5) * 2.0;
        float shown = 1.0 - smoothstep(0.0, max(pattern_gap + footprint * 2.0, 1e-4), vein);
        shown *= pattern_gap / max(pattern_gap + footprint * 2.0, 1e-4);
        s.base_color *= mix(pattern_first * mix(1.0, 0.75 + 0.5 * clouds, pattern_variation), pattern_second, shown);
    } else if (pattern_kind < 4.5) {
        // The wall lies on the plane that the face turns to most, with its rows along the ground.
        vec3 turned = abs(facing);
        vec4 wall = vec4(place.xy, spread.xy);
        if (turned.y > turned.x && turned.y > turned.z) {
            wall = vec4(place.xz, spread.xz);
        } else if (turned.x > turned.z) {
            wall = vec4(place.zy, spread.zy);
        }

        float footprint = max(wall.z, wall.w);
        float row = floor(wall.y / size.y);
        float shift = mod(row, 2.0) * 0.5;
        float column = floor(wall.x / size.x + shift);
        vec2 inside = vec2((fract(wall.x / size.x + shift)) * size.x, fract(wall.y / size.y) * size.y);
        float border = min(min(inside.x, size.x - inside.x), min(inside.y, size.y - inside.y)) - pattern_gap * 0.5;
        float mean = max(1.0 - pattern_gap / size.x, 0.0) * max(1.0 - pattern_gap / size.y, 0.0);
        float far = smoothstep(0.15, 0.5, footprint / size.y);
        float brick = mix(effects3d_edge(border, footprint), mean, far);
        vec3 picked = effects3d_hash(vec3(column, row, 7.0));
        float dirt = effects3d_layers(place / size.y * 3.0, span / size.y * 3.0);
        float tone = 1.0 + (mix(picked.x, 0.5, far) - 0.5) * pattern_variation + (dirt - 0.5) * pattern_variation;
        s.base_color *= mix(pattern_second * (0.8 + 0.4 * dirt), pattern_first * tone, brick);
        s.roughness = clamp(s.roughness + (1.0 - brick) * 0.1, 0.0, 1.0);
        height = (smoothstep(0.0, max(pattern_gap, 1e-4), border) + dirt * 0.3) * pattern_relief * (1.0 - far);
    } else if (pattern_kind < 5.5) {
        float footprint = span / size.x;
        vec3 flow = place / size.x + vec3(0.0, f.time * pattern_speed / size.x, 0.0);
        float ridge = abs(effects3d_layers(flow, footprint) - 0.5) * 4.0;
        float crack = 1.0 - smoothstep(pattern_gap * 0.4, max(pattern_gap, 1e-4), ridge);
        float heat = 0.7 + 0.3 * sin(f.time * 0.9 + kEffects3DTau * effects3d_noise(place / size.x * 0.5, footprint * 0.5));
        s.base_color *= pattern_first * mix(1.0, 0.6 + 0.8 * ridge, pattern_variation);
        s.emission += pattern_second * (crack + 0.04 * (1.0 - smoothstep(0.0, 1.0, ridge))) * heat * pattern_glow;
        height = min(ridge, 1.0) * pattern_relief;
    } else {
        // The value of the data, along the range of the map, in flat steps when the map has them.
        float value = color_map_source < 0.5 ? texel.r : color_map_source < 1.5 ? f.uv.x : color_map_source < 2.5 ? place.y : f.custom0.w;
        float reach = color_map_range.y - color_map_range.x;
        float share = clamp((value - color_map_range.x) / (abs(reach) > 1e-12 ? reach : 1.0), 0.0, 1.0);
        if (color_map_steps > 0.5) {
            share = (min(floor(share * color_map_steps), color_map_steps - 1.0) + 0.5) / color_map_steps;
        }
        s.base_color = effects3d_color_map(share) * surface_color.rgb;
    }

    if (pattern_relief > 0.0) {
        s.normal = haylen_bump_normal(f, s.normal, vec2(dFdx(height), dFdy(height)));
    }
}

// The slope of the rings that drops make on water: each cell of the plane takes a drop at its own time and place, whose ring grows and fades.
vec2 effects3d_rain(vec2 place, float time, float rain) {
    vec2 slope = vec2(0.0);
    for (int layer = 0; layer < 2; ++layer) {
        vec2 grid = place * (layer == 0 ? 5.0 : 7.3) + float(layer) * 3.7;
        vec2 cell = floor(grid);
        float beat = time * (layer == 0 ? 1.3 : 1.7) + effects3d_hash(vec3(cell, float(layer))).x;
        vec3 drop = effects3d_hash(vec3(cell, floor(beat) + 11.0));
        float age = fract(beat);
        vec2 away = grid - cell - 0.5 - (drop.xy - 0.5) * 0.4;
        float reach = length(away);
        float ring = reach - age * 0.3;
        float wave = sin(ring * 50.0) * (1.0 - smoothstep(0.0, 0.1, abs(ring))) * (1.0 - age);
        slope += away / max(reach, 1e-4) * wave * step(drop.z, rain);
    }
    return slope;
}

// Rain darkens what soaks it up, smooths what it covers and stands in puddles on the ground, whose water lies flat and takes the rings of the drops.
void effects3d_wet(HaylenFragment f, inout HaylenSurface s) {
    float wetness = clamp(wet_amount * mix(1.0, weather_wetness, wet_follows_weather), 0.0, 1.0);
    float puddles = clamp(wet_puddles * mix(1.0, weather_puddles, wet_follows_weather), 0.0, 1.0);
    float rain = clamp(wet_rain * mix(1.0, weather_rain, wet_follows_weather), 0.0, 1.0);
    vec3 ground = vec3(f.world_position.x, 0.0, f.world_position.z);
    float span = max(length(dFdx(f.world_position)), length(dFdy(f.world_position)));
    float size = max(wet_puddle_size, 1e-3);

    float hollow = smoothstep(0.25, 0.75, effects3d_layers(ground / size, span / size));
    float level = smoothstep(0.0, 0.12, puddles * 1.12 - hollow) * smoothstep(0.85, 0.97, f.face_normal.y) * step(1e-3, puddles);
    float soak = wetness * (1.0 - s.metallic) * smoothstep(0.1, 0.6, s.roughness);
    s.base_color *= mix(1.0, 0.45, max(soak, level * 0.8));
    s.roughness = mix(mix(s.roughness, max(s.roughness * 0.35, 0.08), wetness), 0.03, level);
    s.metallic *= 1.0 - level;
    s.normal = normalize(mix(s.normal, vec3(0.0, 1.0, 0.0), level));

    vec2 rings = effects3d_rain(f.world_position.xz, f.time, rain) * (1.0 - smoothstep(0.01, 0.04, span));
    s.normal = normalize(s.normal + vec3(rings.x, 0.0, rings.y) * level * 0.35);
}
#endif

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    vec4 color = surface_color * f.color;
    vec3 texel = vec3(1.0);
#ifdef HAYLEN_UV
    vec4 read = texture(sampler2D(surface_texture, surface_sampler), f.uv);
    if (surface_texture_encoded > 0.5) {
        read.rgb = haylen_decode_srgb(read.rgb);
    }
    color *= read;
    texel = read.rgb;
#endif
    s.base_color = color.rgb;
    s.alpha = color.a;
    s.roughness = surface_roughness;
    s.metallic = surface_metallic;
    s.emission = surface_emission;
    vec3 object_place = f.custom0.xyz;

#ifdef EFFECTS3D_LOOK
    if (pattern_kind > 0.5) {
        effects3d_pattern(f, object_place, texel, s);
    }
#endif

    // The surface goes where the noise lies below the amount, and what is about to go glows. At 0 the whole surface shows without a glow, and at 1 nothing is left.
    if (dissolve_amount > 0.0) {
        float size = max(dissolve_size, 1e-4);
        float span = max(length(dFdx(object_place)), length(dFdy(object_place)));
        float edge = max(dissolve_edge_width, 1e-3);
        float left = smoothstep(0.2, 0.8, effects3d_layers(object_place / size, span / size)) - dissolve_amount * (1.0 + edge) + edge;
        float burn = 1.0 - clamp(left / edge, 0.0, 1.0);
        s.alpha *= effects3d_edge(left, fwidth(left)) * step(dissolve_amount, 0.9999);
        s.emission += dissolve_edge_color * burn * burn;
        s.base_color *= 1.0 - burn;
    }

    // The surface ends at the plane, with a band of color along the cut, and the back faces that the cut opens show the color of the inside, lit as the flat face of a solid.
    float plane_length = length(cut_plane.xyz);
    if (plane_length > 0.0) {
        vec3 place = cut_space < 0.5 ? f.world_position : object_place;
        float kept = (cut_plane.w - dot(cut_plane.xyz, place)) / plane_length;
        s.alpha *= effects3d_edge(kept, fwidth(kept));
        float band = 1.0 - effects3d_edge(kept - cut_edge_width, fwidth(kept));
        if (!gl_FrontFacing && cut_inside_color.a > 0.0) {
            s.base_color = mix(s.base_color, cut_inside_color.rgb, cut_inside_color.a);
            s.metallic = 0.0;
            s.roughness = 0.9;
            s.normal = cut_space < 0.5 ? cut_plane.xyz / plane_length : s.normal;
        } else if (cut_edge_width > 0.0) {
            s.emission += cut_edge_color * band;
        }
    }

#ifndef HAYLEN_CASTER
    // The opening is a cone from the camera to its target, so it keeps one size on the screen, and only what stands in front of the target opens. A shadow map keeps the surface whole.
    if (see_through_target.w > 0.0) {
        vec3 toward = see_through_target.xyz - haylen_draw_eye;
        float reach = max(length(toward), 1e-4);
        vec3 along = toward / reach;
        vec3 offset = f.world_position - haylen_draw_eye;
        float depth = dot(offset, along);
        float away = length(offset - along * depth) * reach / max(depth, 1e-3);
        float radius = see_through_target.w;
        float closed = smoothstep(radius * (1.0 - clamp(see_through_feather, 0.0, 1.0)) - 1e-4, radius, away);
        s.alpha *= max(closed, smoothstep(reach - radius, reach, depth));
    }
#endif

#ifdef EFFECTS3D_LOOK
    if (wet_amount > 0.0) {
        effects3d_wet(f, s);
    }
#endif

    // An unlit surface shows its base color alone, so the glow joins it.
#if !defined(HAYLEN_LIT) && !defined(HAYLEN_GBUFFER)
    s.base_color += s.emission;
#endif
}
@end

// A ready material is lit or unlit, skinned or not, with or without normals, texture coordinates and vertex colors, cut by its effects or drawn whole, in the views with the soft filters of the shadows of their lights, the G-buffer, the mask of outlines and the shadow maps with the moments of the variance filters, and again in the passes that draw the views of two eyes at once.
@variants surface3d (lit) [normal] [uv] [color] [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin]
@variants surface3d [normal] [uv] [color] [mask] [logdepth] [skin]
@variants surface3d (gbuffer) [normal] [uv] [color] [mask] [motion] [logdepth] [skin]
@variants surface3d (caster) [uv] [color] [mask] [depthmoments] [skin|preskinned]
@variants surface3d (outline) [normal] [uv] [color] [mask] [logdepth] [skin]
@variants surface3d (stereo) (lit) [normal] [uv] [color] [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin]
@variants surface3d (stereo) [normal] [uv] [color] [mask] [logdepth] [skin]
@variants surface3d (stereo) (gbuffer) [normal] [uv] [color] [mask] [motion] [logdepth] [skin]
@variants surface3d (stereo) (caster) [uv] [color] [mask] [skin]
@variants surface3d (stereo) (outline) [normal] [uv] [color] [mask] [logdepth] [skin]
