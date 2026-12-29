// The surface of a terrain on the surface contract of `haylen/3d/surface3d.glsl`: up to 8 paint layers, whose weights two images over the whole terrain hold, four layers each, and whose colors with their heights and normals two texture arrays hold, one layer of the arrays for each paint layer. Layers blend by their heights where they meet, so stones show through sand before the sand covers them, steep slopes take their textures along the three axes of the world, so cliffs show no stretched texels, far ground takes larger tiles, so the repeats fade with the distance, and stochastic tiling hides the repeats of every tile.
@include haylen/3d/surface3d.glsl

@block surface_vertex
void haylen_vertex(inout HaylenVertex v) {
}
@end

@block surface_fragment
// The material of the terrain: the area that the weight images cover, the corner of the smallest x and z with 1 over the size on each axis, the settings: the count of the layers, the depth in meters over which heights blend, and the cosines of the slopes where the projections along the axes start and finish, the distance: where the far tiles start and finish in meters along the camera, how many times larger the far tiles are, and the cell of the stochastic tiling in meters, 0 without it, and for each layer the size of its tile in meters, its roughness, its metallic share and the strength of its normal texture.
layout(binding=6) uniform terrain3d_material {
    vec4 terrain_area;
    vec4 terrain_settings;
    vec4 terrain_distance;
    vec4 terrain_layers[8];
};

// The weights of the layers 1 to 4 and 5 to 8 in the channels of two images, the color of each layer with its height in the alpha channel, and the normal of each layer in the space of its tangents.
layout(binding=0) uniform texture2D terrain_weights_low;
layout(binding=0) uniform sampler terrain_weights_low_sampler;
layout(binding=1) uniform texture2D terrain_weights_high;
layout(binding=1) uniform sampler terrain_weights_high_sampler;
layout(binding=2) uniform texture2DArray terrain_colors;
layout(binding=2) uniform sampler terrain_colors_sampler;
layout(binding=3) uniform texture2DArray terrain_normals;
layout(binding=3) uniform sampler terrain_normals_sampler;

// A sample of a layer: its color with its height, and its normal in the world.
struct TerrainSample {
    vec4 color;
    vec3 normal;
};

// The places of one lookup of every layer at one scale, in meters, with the slopes of each projection across the pixel, which every lookup takes through `textureGrad`, since a lookup of a layer runs only where the layer shows.
struct TerrainLookup {
    HaylenStochastic ground;
    HaylenTriplanar sides;
    vec2 x_slope_x;
    vec2 x_slope_y;
    vec2 z_slope_x;
    vec2 z_slope_y;
    float steep;
    bool stochastic;
};

vec4 terrain_color(vec2 uv, vec2 slope_x, vec2 slope_y, float layer) {
    return textureGrad(sampler2DArray(terrain_colors, terrain_colors_sampler), vec3(uv, layer), slope_x, slope_y);
}

vec3 terrain_normal(vec2 uv, vec2 slope_x, vec2 slope_y, float layer, float strength) {
    vec3 normal = textureGrad(sampler2DArray(terrain_normals, terrain_normals_sampler), vec3(uv, layer), slope_x, slope_y).rgb * 2.0 - 1.0;
    return vec3(normal.xy * strength, normal.z);
}

// A layer seen from above, through stochastic tiling where the material asks for it.
TerrainSample terrain_ground(TerrainLookup lookup, int layer, float scale, vec3 surface_normal) {
    float index = float(layer);
    float strength = terrain_layers[layer].w;
    vec2 slope_x = lookup.ground.slope_x * scale;
    vec2 slope_y = lookup.ground.slope_y * scale;
    TerrainSample result;
    vec3 flat_normal;
    if (lookup.stochastic) {
        vec4 first = terrain_color(lookup.ground.first * scale, slope_x, slope_y, index);
        vec4 second = terrain_color(lookup.ground.second * scale, slope_x, slope_y, index);
        vec4 third = terrain_color(lookup.ground.third * scale, slope_x, slope_y, index);
        result.color = haylen_stochastic_blend(lookup.ground, first, second, third);
        vec3 first_normal = terrain_normal(lookup.ground.first * scale, slope_x, slope_y, index, strength);
        vec3 second_normal = terrain_normal(lookup.ground.second * scale, slope_x, slope_y, index, strength);
        vec3 third_normal = terrain_normal(lookup.ground.third * scale, slope_x, slope_y, index, strength);
        flat_normal = first_normal * lookup.ground.weights.x + second_normal * lookup.ground.weights.y + third_normal * lookup.ground.weights.z;
    } else {
        vec2 uv = lookup.ground.first * scale;
        result.color = terrain_color(uv, slope_x, slope_y, index);
        flat_normal = terrain_normal(uv, slope_x, slope_y, index, strength);
    }

    HaylenTriplanar above = lookup.sides;
    above.weights = vec3(0.0, 1.0, 0.0);
    result.normal = haylen_triplanar_normal(above, surface_normal, vec3(0.0, 0.0, 1.0), flat_normal, vec3(0.0, 0.0, 1.0));
    return result;
}

// A layer projected along the three axes of the world, for steep slopes.
TerrainSample terrain_sides(TerrainLookup lookup, int layer, float scale, vec3 surface_normal) {
    float index = float(layer);
    float strength = terrain_layers[layer].w;
    vec2 ground_x = lookup.ground.slope_x * scale;
    vec2 ground_y = lookup.ground.slope_y * scale;
    vec4 x = terrain_color(lookup.sides.x * scale, lookup.x_slope_x * scale, lookup.x_slope_y * scale, index);
    vec4 y = terrain_color(lookup.sides.y * scale, ground_x, ground_y, index);
    vec4 z = terrain_color(lookup.sides.z * scale, lookup.z_slope_x * scale, lookup.z_slope_y * scale, index);
    vec3 x_normal = terrain_normal(lookup.sides.x * scale, lookup.x_slope_x * scale, lookup.x_slope_y * scale, index, strength);
    vec3 y_normal = terrain_normal(lookup.sides.y * scale, ground_x, ground_y, index, strength);
    vec3 z_normal = terrain_normal(lookup.sides.z * scale, lookup.z_slope_x * scale, lookup.z_slope_y * scale, index, strength);
    TerrainSample result;
    result.color = haylen_triplanar_blend(lookup.sides, x, y, z);
    result.normal = haylen_triplanar_normal(lookup.sides, surface_normal, x_normal, y_normal, z_normal);
    return result;
}

// A layer at one scale, from above on gentle slopes, along the axes on steep ones and both between.
TerrainSample terrain_layer(TerrainLookup lookup, int layer, float scale, vec3 surface_normal) {
    if (lookup.steep <= 0.0) {
        return terrain_ground(lookup, layer, scale, surface_normal);
    }

    TerrainSample sides = terrain_sides(lookup, layer, scale, surface_normal);
    if (lookup.steep >= 1.0) {
        return sides;
    }

    TerrainSample ground = terrain_ground(lookup, layer, scale, surface_normal);
    TerrainSample result;
    result.color = mix(ground.color, sides.color, lookup.steep);
    result.normal = normalize(mix(ground.normal, sides.normal, lookup.steep));
    return result;
}

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    vec2 area = (f.world_position.xz - terrain_area.xy) * terrain_area.zw;
    vec4 low = texture(sampler2D(terrain_weights_low, terrain_weights_low_sampler), area);
    vec4 high = texture(sampler2D(terrain_weights_high, terrain_weights_high_sampler), area);
    float weights[8] = float[8](low.r, low.g, low.b, low.a, high.r, high.g, high.b, high.a);
    int count = clamp(int(terrain_settings.x + 0.5), 1, 8);

    // Every lookup of the layers shares the slopes of its coordinates in meters, so a layer that shows in only part of a pixel block samples the same mip level as its neighbors.
    TerrainLookup lookup;
    lookup.stochastic = terrain_distance.w > 0.0;
    lookup.ground = haylen_stochastic(f.world_position.xz, max(terrain_distance.w, 1e-3));
    if (!lookup.stochastic) {
        lookup.ground.first = f.world_position.xz;
    }
    lookup.sides = haylen_triplanar(f.world_position, f.face_normal, 1.0, 4.0);
    lookup.x_slope_x = dFdx(lookup.sides.x);
    lookup.x_slope_y = dFdy(lookup.sides.x);
    lookup.z_slope_x = dFdx(lookup.sides.z);
    lookup.z_slope_y = dFdy(lookup.sides.z);
    lookup.steep = 1.0 - smoothstep(terrain_settings.w, terrain_settings.z, abs(f.face_normal.y));
    float far = smoothstep(terrain_distance.x, terrain_distance.y, f.view_depth);

    // Each layer that shows takes its weight raised by its height, and the layers that reach within the blend depth of the highest one share the point, so the higher material shows through where layers meet.
    TerrainSample samples[8];
    float raised[8];
    float highest = -1.0;
    for (int layer = 0; layer < count; ++layer) {
        raised[layer] = -1.0;
        if (weights[layer] >= 0.004) {
            float scale = 1.0 / max(terrain_layers[layer].x, 1e-3);
            TerrainSample near_sample;
            TerrainSample far_sample;
            if (far < 1.0) {
                near_sample = terrain_layer(lookup, layer, scale, f.face_normal);
            }
            if (far > 0.0) {
                far_sample = terrain_layer(lookup, layer, scale / max(terrain_distance.z, 1.0), f.face_normal);
            }
            if (far <= 0.0) {
                samples[layer] = near_sample;
            } else if (far >= 1.0) {
                samples[layer] = far_sample;
            } else {
                samples[layer].color = mix(near_sample.color, far_sample.color, far);
                samples[layer].normal = normalize(mix(near_sample.normal, far_sample.normal, far));
            }

            raised[layer] = weights[layer] + samples[layer].color.a * terrain_settings.y;
            highest = max(highest, raised[layer]);
        }
    }

    vec3 color = vec3(0.0);
    vec3 normal = vec3(0.0);
    vec2 surface = vec2(0.0);
    float total = 0.0;
    for (int layer = 0; layer < count; ++layer) {
        float share = max(raised[layer] - highest + max(terrain_settings.y, 1e-3), 0.0);
        if (raised[layer] >= 0.0 && share > 0.0) {
            color += samples[layer].color.rgb * share;
            normal += samples[layer].normal * share;
            surface += terrain_layers[layer].yz * share;
            total += share;
        }
    }

    if (total <= 0.0) {
        return;
    }

    s.base_color = color / total;
    s.normal = normalize(normal);
    s.roughness = surface.x / total;
    s.metallic = surface.y / total;
}
@end

// A terrain is lit, with the normals and the texture coordinates of the meshes of its tiles, and takes shadows with the soft filters of their lights, the light of the screen, the G-buffer, the mask of outlines, the shadow maps with the moments of the variance filters and logarithmic depth. A terrain in the views of two eyes that a pass of two views draws at once takes every variant of the views, of the G-buffer of their depth prepass, of the mask of their outlines and of the casters of their planar shadows again with `stereo`.
@variants surface3d (lit) (normal) (uv) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth]
@variants surface3d (gbuffer) (normal) (uv) [motion] [logdepth]
@variants surface3d (caster) (uv) [depthmoments]
@variants surface3d (outline) (normal) (uv) [logdepth]
@variants surface3d (stereo) (lit) (normal) (uv) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth]
@variants surface3d (stereo) (gbuffer) (normal) (uv) [motion] [logdepth]
@variants surface3d (stereo) (caster) (uv)
@variants surface3d (stereo) (outline) (normal) (uv) [logdepth]
