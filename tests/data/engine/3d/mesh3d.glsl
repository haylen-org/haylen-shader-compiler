// The standard surface of 3D, the surface shader of every material without a shader of its own, on the surface contract of `haylen/3d/surface3d.glsl`: its base color times its base color texture and the colors of the vertices, and for a lit surface the metallic and roughness model of glTF with its textures, its emission and its transmission. Besides the features of the contract, the renderer compiles it with `HAYLEN_MAPS` for a lit surface with texture coordinates that reads the metallic and roughness, normal, occlusion and emissive textures of its material, while `HAYLEN_UV` means a base color texture, with `HAYLEN_PROJECTED` for a surface whose material projects its textures on a mesh without texture coordinates, which reads its base color texture along the projection and, for a lit surface, every texture of its material, and with `HAYLEN_EXTENSIONS` for a surface whose material has extensions, which reads the layers of a lit surface, the maps of its map texture, the flakes of its base, its relief, its bump map, its detail maps, its alpha map, its light map and the maps of its transmission and thickness, and reads its textures along a projection or by stochastic tiling, and with `HAYLEN_DISPLACED` for a surface of a mesh with normals and texture coordinates whose displacement map moves its vertices, which every pass draws it with. The views draw a material of a cheap model, Lambert or Blinn and Phong, with `HAYLEN_SIMPLE`, and one that shows a value in place of the lights, such as a matcap, its normal, its distance or the sky around it, with `HAYLEN_DISPLAY`.
@feature maps HAYLEN_MAPS HAYLEN_UV
@feature projected HAYLEN_PROJECTED
@feature displaced HAYLEN_DISPLACED
@feature simple HAYLEN_SIMPLE
@feature display HAYLEN_DISPLAY
@include haylen/3d/surface3d.glsl

@block mesh3d_turn
// Coordinates through the two rows of a transform.
vec2 turn_coordinates(vec4 first, vec4 second, vec2 coordinates) {
    return vec2(dot(first.xyz, vec3(coordinates, 1.0)), dot(second.xyz, vec3(coordinates, 1.0)));
}
@end

@block mesh3d_maps
// The layers of the material: the clear coat with its roughness and the scale of its normal map, with the retroreflection of the base in its fourth number, the sheen color in linear light with its roughness, the specular color in linear light with the strength of the specular layer, the thin film with its index of refraction and the thinnest and thickest film in nanometers, the stretch of the highlight with the cosine and the sine of the turn of its direction, the color of the diffuse light that passes from behind in linear light with its share, the flakes with their share of the base, the cells of the flakes for each unit of the texture coordinates, the tilt of their normals and their roughness, the color of the flakes in linear light, the color of the subsurface in linear light with its share, the radius of the subsurface in meters for each color with the anisotropy of its scattering, and the relief: the height scale in units of the texture coordinates, the scale of the detail normal map, the range of the light map and the height in meters of the bump map from black to white, and the displacement: the height in meters of the displacement map from black to white, the height of its black, and 1 when the normal texture holds normals in the space of the mesh, and the shading: the number of bands of a toon surface, the share of a band that its edges soften over, how far the highlights of hair shift along the normal and the anisotropy of the scatter of the transmission, and the color of that scatter in linear light with its share. Then two rows for each map of the material, in the order of `Material3D::getMaps` of the engine: the rows of the turn of the texture coordinates of the map, with the layer of the map texture in the fourth number of the first row, or -1 for no map, and in the fourth number of the second row the set of texture coordinates plus 2 times the wrap across plus 8 times the wrap down, 0 to clamp, 1 to repeat and 2 to mirror.
layout(binding=7) uniform mesh3d_extensions {
    vec4 layer_clearcoat;
    vec4 layer_sheen;
    vec4 layer_specular;
    vec4 layer_iridescence;
    vec4 layer_anisotropy;
    vec4 layer_diffuse_transmission;
    vec4 layer_flakes;
    vec4 layer_flake_color;
    vec4 layer_subsurface;
    vec4 layer_subsurface_radius;
    vec4 layer_relief;
    vec4 layer_displacement;
    vec4 layer_shading;
    vec4 layer_transmission_scatter;
    vec4 map_rows[54];
};

const int kLayerClearcoat = 0;
const int kLayerClearcoatRoughness = 1;
const int kLayerClearcoatNormal = 2;
const int kLayerSheenColor = 3;
const int kLayerSheenRoughness = 4;
const int kLayerSpecular = 5;
const int kLayerSpecularColor = 6;
const int kLayerIridescence = 7;
const int kLayerIridescenceThickness = 8;
const int kLayerAnisotropy = 9;
const int kLayerDiffuseTransmission = 10;
const int kLayerDiffuseTransmissionColor = 11;
const int kLayerSubsurface = 12;
const int kLayerSubsurfaceColor = 13;
const int kLayerAlpha = 14;
const int kLayerHeight = 15;
const int kLayerDetailColor = 16;
const int kLayerDetailNormal = 17;
const int kLayerLightMap = 18;
const int kLayerTransmission = 19;
const int kLayerThickness = 20;
const int kLayerRetroreflection = 21;
const int kLayerBump = 22;
const int kLayerDisplacement = 23;
const int kLayerToonRamp = 24;
const int kLayerTransmissionScatter = 25;
const int kLayerTransmissionScatterColor = 26;

float wrap_map(float coordinate, float mode, float half_texel) {
    if (mode > 1.5) {
        float folded = mod(coordinate, 2.0);
        return folded > 1.0 ? 2.0 - folded : folded;
    }
    return mode > 0.5 ? coordinate : clamp(coordinate, half_texel, 1.0 - half_texel);
}

// The coordinates of a map wrapped by its wraps, with its layer, where a map texture of the size given in texels holds its texel.
vec3 wrap_place(vec4 first, vec4 second, vec2 coordinates, vec2 texels) {
    vec2 half_texel = 0.5 / texels;
    float wrap_across = mod(floor(second.w * 0.5), 4.0);
    float wrap_down = floor(second.w / 8.0);
    return vec3(wrap_map(coordinates.x, wrap_across, half_texel.x), wrap_map(coordinates.y, wrap_down, half_texel.y), first.w);
}
@end

@block surface_vertex
#ifdef HAYLEN_EXTENSIONS
@include_block mesh3d_turn
@include_block mesh3d_maps
#endif
#ifdef HAYLEN_DISPLACED
// The map texture of the material again, as the vertex stage reads its displacement map, since each stage binds its textures at slots of its own, through the sampler of single texels of the deformations, which a mesh without them declares here.
layout(binding=10) uniform texture2DArray displacement_texture;
#if !defined(HAYLEN_SKIN) && !defined(HAYLEN_MORPH)
layout(binding=10) uniform sampler haylen_deform_sampler;
#endif

float displacement_texel(vec4 first, vec4 second, vec2 texel, vec2 texels) {
    vec2 wraps = vec2(mod(floor(second.w * 0.5), 4.0), floor(second.w / 8.0));
    float across = wraps.x > 0.5 && wraps.x < 1.5 ? mod(texel.x, texels.x) : clamp(texel.x, 0.0, texels.x - 1.0);
    float down = wraps.y > 0.5 && wraps.y < 1.5 ? mod(texel.y, texels.y) : clamp(texel.y, 0.0, texels.y - 1.0);
    return texelFetch(sampler2DArray(displacement_texture, haylen_deform_sampler), ivec3(int(across), int(down), int(first.w + 0.5)), 0).r;
}

// The red of the displacement map at the vertex, blended from its four nearest texels, which every graphics API reads alike in a vertex stage.
float displacement_height(HaylenVertex v) {
    vec4 first = map_rows[kLayerDisplacement * 2];
    vec4 second = map_rows[kLayerDisplacement * 2 + 1];
    vec2 texels = vec2(textureSize(sampler2DArray(displacement_texture, haylen_deform_sampler), 0).xy);
    vec2 coordinates = turn_coordinates(first, second, mod(second.w, 2.0) > 0.5 ? v.uv1 : v.uv);
    vec2 place = wrap_place(first, second, coordinates, texels).xy * texels - 0.5;
    vec2 corner = floor(place);
    vec2 share = place - corner;
    float top = mix(displacement_texel(first, second, corner, texels), displacement_texel(first, second, corner + vec2(1.0, 0.0), texels), share.x);
    float bottom = mix(displacement_texel(first, second, corner + vec2(0.0, 1.0), texels), displacement_texel(first, second, corner + vec2(1.0, 1.0), texels), share.x);
    return mix(top, bottom, share.y);
}
#endif

// The displacement map moves each vertex along the normal of its mesh by the red of the map at the vertex, in meters of the mesh, which follow the scale of its instance, in every pass, so the shape, the depth and the shadows of the surface show its relief. A normal texture in the space of the mesh turns with the skin of the mesh.
void haylen_vertex(inout HaylenVertex v) {
#ifdef HAYLEN_DISPLACED
    v.world_position += v.world_normal * ((displacement_height(v) * layer_displacement.x + layer_displacement.y) * haylen_instance_scale(v.model));
#endif
#if defined(HAYLEN_EXTENSIONS) && (defined(HAYLEN_LIT) || defined(HAYLEN_DISPLAY)) && defined(HAYLEN_SKIN)
    if (layer_displacement.z > 0.5) {
        v.normal_matrix = v.normal_matrix * haylen_deform_turn(v.previous);
    }
#endif
}
@end

@block surface_fragment
// The material of the surface: the base color in linear light, the settings, of which the second number is 1 when the base color texture holds sRGB values that the sampler does not decode, the surface: the metallic share, the roughness, the scale of the normal texture and the strength of the occlusion texture, and the emission in linear light times its strength, with 1 in its last number when the emissive texture holds sRGB values that the sampler does not decode, the transmission: its share, the index of refraction, the thickness in meters and 1 over the attenuation distance, the attenuation color in linear light with the refraction of the volume, `kHaylenRefractionThin`, `kHaylenRefractionSphere` or `kHaylenRefractionPlanar`, the volume: the dispersion, the distance from the camera where the fade starts, 1 over the signed length of the fade and 1 when the surface fades with the distance, and the projection of the textures: 0 along the texture coordinates, 1 along the axes of the world and 2 along the axes of the mesh, the repeats of a texture in each meter, the sharpness of the blend between the planes and 1 for stochastic tiling, the model: the shading of the lights, a `kHaylenShading` number, or what a surface without lights displays, a `kDisplay` number, the distance in meters that shows as white, 1 over the signed length of the range from it to the distance that shows as black, and 1 when the matcap texture holds sRGB values that the sampler does not decode, and the sky that the surface shows without the reflections of the lit models: 0 for none, 1 for its reflection and 2 for its refraction, laid on the color by 0 for a product, 1 for a mix and 2 for a sum, and its strength. Then two rows for each texture of the material, the base color, the metallic and roughness, the normal, the occlusion and the emissive texture: the rows of the turn of the texture coordinates of the texture, with the layout of a stereo image in the fourth number of the first row, 0 for one image, 1 side by side and 2 top and bottom, and the set of texture coordinates in the fourth number of the second row.
layout(binding=6) uniform mesh3d_material {
    vec4 base_color;
    vec4 material_settings;
    vec4 surface;
    vec4 emission;
    vec4 transmission;
    vec4 attenuation;
    vec4 volume;
    vec4 projection;
    vec4 model_numbers;
    vec4 sky_numbers;
    vec4 texture_rows[10];
};

const int kTextureBaseColor = 0;
const int kTextureMetallicRoughness = 1;
const int kTextureNormal = 2;
const int kTextureOcclusion = 3;
const int kTextureEmissive = 4;

const int kDisplayColor = 0;
const int kDisplayMatcap = 1;
const int kDisplayNormal = 2;
const int kDisplayDepth = 3;
const int kDisplayDistance = 4;

@include_block mesh3d_turn

// The texture coordinates of the mesh that a texture or a map reads, the second set when the lowest bit of the fourth number of the second row of its transform is set.
vec2 mesh_coordinates(vec4 second, HaylenFragment f) {
#ifdef HAYLEN_UV1
    return mod(second.w, 2.0) > 0.5 ? f.uv1 : f.uv;
#else
    return f.uv;
#endif
}

vec2 transform_coordinates(vec4 first, vec4 second, HaylenFragment f) {
    return turn_coordinates(first, second, mesh_coordinates(second, f));
}

// The coordinates of the half of a stereo image that the eye of the fragment reads, from coordinates of 0 to 1 over the image of one eye: the left half or the right half side by side, and the top half or the bottom half top and bottom.
vec2 eye_coordinates(float stereo_layout, vec2 coordinates) {
    float eye = haylen_draw_eye_index();
    if (stereo_layout > 1.5) {
        return vec2(coordinates.x, (coordinates.y + eye) * 0.5);
    }
    if (stereo_layout > 0.5) {
        return vec2((coordinates.x + eye) * 0.5, coordinates.y);
    }
    return coordinates;
}

vec2 texture_coordinates(int texture_index, HaylenFragment f) {
    return transform_coordinates(texture_rows[texture_index * 2], texture_rows[texture_index * 2 + 1], f);
}

#ifdef HAYLEN_EXTENSIONS
@include_block mesh3d_maps

// The maps of the material, one layer each of one texture array of the material, whose sampler repeats, so each map wraps itself by its own wrap.
layout(binding=9) uniform texture2DArray map_texture;
layout(binding=7) uniform sampler map_sampler;

uint layer_hash(uvec2 cell) {
    uint value = cell.x * 1664525u + cell.y * 1013904223u;
    value ^= value >> 16u;
    value *= 2246822519u;
    value ^= value >> 13u;
    value *= 3266489917u;
    return value ^ (value >> 16u);
}

// The triplanar lookup of the projection of the material, in the world or in the space of the mesh, whose normal there a mesh without normals takes from its face.
HaylenTriplanar projection_lookup(HaylenFragment f) {
    if (projection.x < 1.5) {
        return haylen_triplanar(f.world_position, normalize(f.face_normal), projection.y, projection.z);
    }

    vec3 face = cross(dFdx(f.object_position), dFdy(f.object_position));
    vec3 normal = dot(f.object_normal, f.object_normal) > 1e-12 ? f.object_normal : face;
    return haylen_triplanar(f.object_position, normalize(normal), projection.y, projection.z);
}
#endif

// The most places that the reads of a texture take, and the most planes they take them on: nine on the three planes of a projection with stochastic tiling, and one without the extensions.
#ifdef HAYLEN_EXTENSIONS
const int kMostReads = 9;
const int kMostPlanes = 3;
#else
const int kMostReads = 1;
const int kMostPlanes = 1;
#endif

// The reads of one texture of the material, which the surface samples itself, since the shader languages pass no texture to a function: one place along the texture coordinates, one on each plane of a projection, and three shifted places of stochastic tiling for each of those, each place with the slopes of its coordinates across the pixel, so the shifts and the planes never change the mip level. The surface writes the sample of each place into `samples`, then blends them.
struct TextureReads {
    int count;
    int plane_count;
    vec2 coordinates[kMostPlanes];
    vec2 places[kMostReads];
    vec2 across[kMostReads];
    vec2 down[kMostReads];
    vec4 samples[kMostReads];
#ifdef HAYLEN_EXTENSIONS
    HaylenTriplanar planes;
    HaylenStochastic tiles[kMostPlanes];
#endif
};

// The reads of a texture of the material at the point, along the texture coordinates of the mesh, or along the planes that face the axes of a projection, whose coordinates the transform of the texture turns as it turns texture coordinates, each read at random by stochastic tiling where the material asks for it.
TextureReads texture_reads(int texture_index, HaylenFragment f) {
    vec4 first = texture_rows[texture_index * 2];
    vec4 second = texture_rows[texture_index * 2 + 1];
    TextureReads reads;
    reads.count = 0;
    reads.plane_count = 1;
    for (int plane = 0; plane < kMostPlanes; ++plane) {
        reads.coordinates[plane] = transform_coordinates(first, second, f);
    }
    for (int index = 0; index < kMostReads; ++index) {
        reads.places[index] = vec2(0.0);
        reads.across[index] = vec2(0.0);
        reads.down[index] = vec2(0.0);
        reads.samples[index] = vec4(0.0);
    }
#ifdef HAYLEN_EXTENSIONS
    reads.planes = HaylenTriplanar(vec2(0.0), vec2(0.0), vec2(0.0), vec3(1.0, 0.0, 0.0));
    for (int plane = 0; plane < kMostPlanes; ++plane) {
        reads.tiles[plane] = HaylenStochastic(vec2(0.0), vec2(0.0), vec2(0.0), vec3(1.0, 0.0, 0.0), vec2(0.0), vec2(0.0));
    }
    if (projection.x > 0.5) {
        reads.planes = projection_lookup(f);
        reads.plane_count = 3;
        reads.coordinates[0] = turn_coordinates(first, second, reads.planes.x);
        reads.coordinates[1] = turn_coordinates(first, second, reads.planes.y);
        reads.coordinates[2] = turn_coordinates(first, second, reads.planes.z);
    }
#endif
    for (int plane = 0; plane < kMostPlanes; ++plane) {
        reads.coordinates[plane] = eye_coordinates(first.w, reads.coordinates[plane]);
    }

    // Each place sits at a fixed index of its plane, and every loop runs to a constant bound without leaving early, since HLSL writes the arrays of a structure only at the constant indices of a loop that its compiler unrolls.
    for (int plane = 0; plane < kMostPlanes; ++plane) {
        if (plane < reads.plane_count) {
            vec2 coordinates = reads.coordinates[plane];
#ifdef HAYLEN_EXTENSIONS
            if (projection.w > 0.5) {
                HaylenStochastic tile = haylen_stochastic(coordinates, 1.0);
                reads.tiles[plane] = tile;
                reads.places[plane * 3] = tile.first;
                reads.places[plane * 3 + 1] = tile.second;
                reads.places[plane * 3 + 2] = tile.third;
                for (int corner = 0; corner < 3; ++corner) {
                    reads.across[plane * 3 + corner] = tile.slope_x;
                    reads.down[plane * 3 + corner] = tile.slope_y;
                }
                reads.count += 3;
            } else {
#endif
                reads.places[plane] = coordinates;
                reads.across[plane] = dFdx(coordinates);
                reads.down[plane] = dFdy(coordinates);
                reads.count += 1;
#ifdef HAYLEN_EXTENSIONS
            }
#endif
        }
    }
    return reads;
}

// The sample of one plane of the reads, which blends the three places of stochastic tiling.
vec4 plane_sample(TextureReads reads, int plane) {
#ifdef HAYLEN_EXTENSIONS
    if (projection.w > 0.5) {
        return haylen_stochastic_blend(reads.tiles[plane], reads.samples[plane * 3], reads.samples[plane * 3 + 1], reads.samples[plane * 3 + 2]);
    }
#endif
    return reads.samples[plane];
}

// The texel of the reads, which blends the planes of a projection by their weights.
vec4 blend_reads(TextureReads reads) {
#ifdef HAYLEN_EXTENSIONS
    if (reads.plane_count == 3) {
        return haylen_triplanar_blend(reads.planes, plane_sample(reads, 0), plane_sample(reads, 1), plane_sample(reads, 2));
    }
#endif
    return plane_sample(reads, 0);
}

#if defined(HAYLEN_UV) || defined(HAYLEN_PROJECTED)
layout(binding=0) uniform texture2D base_color_texture;
layout(binding=0) uniform sampler base_color_sampler;
#endif
#ifdef HAYLEN_DISPLAY
// The matcap texture, a picture of a lit ball that gives each direction of the normal seen from the camera its color.
layout(binding=1) uniform texture2D matcap_texture;
layout(binding=1) uniform sampler matcap_sampler;
#endif
#if defined(HAYLEN_MAPS) || (defined(HAYLEN_PROJECTED) && defined(HAYLEN_LIT))
// The metallic share in the blue channel and the roughness in the green one, the normal in the space of the tangents, the occlusion in the red channel and the emission, each of which the renderer replaces with a white texture that changes nothing when the material has none. A surface without lights reads the normal alone.
layout(binding=2) uniform texture2D normal_texture;
layout(binding=2) uniform sampler normal_sampler;
#endif
#if (defined(HAYLEN_MAPS) && !defined(HAYLEN_DISPLAY)) || (defined(HAYLEN_PROJECTED) && defined(HAYLEN_LIT))
layout(binding=1) uniform texture2D metallic_roughness_texture;
layout(binding=1) uniform sampler metallic_roughness_sampler;
layout(binding=3) uniform texture2D occlusion_texture;
layout(binding=3) uniform sampler occlusion_sampler;
layout(binding=4) uniform texture2D emissive_texture;
layout(binding=4) uniform sampler emissive_sampler;
#endif

// The tilt of a normal of a normal map, from -1 to 1 in the space of its coordinates and scaled, turned back from the coordinates that its transform turned into the coordinates of the frame, keeping its tilt.
vec3 untilt_normal(vec4 first, vec4 second, vec3 tangent_normal, float scale) {
    vec2 tilt = tangent_normal.xy * scale;
    vec2 turned = mat2(first.xy, second.xy) * tilt;
    float turned_length = length(turned);
    if (turned_length > 0.0) {
        tilt = turned * (length(tilt) / turned_length);
    }
    return vec3(tilt, tangent_normal.z);
}

#if defined(HAYLEN_MAPS) || (defined(HAYLEN_PROJECTED) && defined(HAYLEN_LIT))
// The normal of the normal texture in the world from its reads. The tangents of the surface run along the texture coordinates that the texture reads, so a turned or mirrored texture turns its normals back into them, keeping their tilt. On the planes of a projection each plane tilts the normal in the frame that its own coordinates span on the surface in the world, which holds for a projection in the space of the mesh too, and the planes blend by their weights. A texture of normals in the space of the mesh turns them into the world by the instance and the skin of the mesh.
vec3 read_normal(HaylenFragment f, TextureReads reads) {
    vec4 first = texture_rows[kTextureNormal * 2];
    vec4 second = texture_rows[kTextureNormal * 2 + 1];
#ifdef HAYLEN_EXTENSIONS
    if (reads.plane_count == 3) {
        vec3 result = vec3(0.0);
        for (int plane = 0; plane < 3; ++plane) {
            vec3 tangent_normal = untilt_normal(first, second, plane_sample(reads, plane).rgb * 2.0 - 1.0, surface.z);
            result += haylen_coordinate_frame(f, f.face_normal, reads.coordinates[plane]) * tangent_normal * reads.planes.weights[plane];
        }
        return normalize(result);
    }
#if defined(HAYLEN_LIT) || defined(HAYLEN_DISPLAY)
    if (layer_displacement.z > 0.5) {
        return haylen_object_map_normal(f, blend_reads(reads).rgb * 2.0 - 1.0);
    }
#endif
#endif
    vec3 tangent_normal = blend_reads(reads).rgb * 2.0 - 1.0;
    HaylenFragment frame = f;
    frame.uv = mesh_coordinates(second, f);
    return haylen_map_normal(frame, untilt_normal(first, second, tangent_normal, surface.z));
}
#endif

#ifdef HAYLEN_EXTENSIONS
// A map at coordinates of its own with their slopes, wrapped by its wraps, which come after the slopes, so the seam of a repeated or mirrored map keeps its mip level.
vec4 sample_map(vec4 first, vec4 second, vec2 coordinates, vec2 across, vec2 down) {
    return textureGrad(sampler2DArray(map_texture, map_sampler), wrap_place(first, second, coordinates, vec2(textureSize(sampler2DArray(map_texture, map_sampler), 0).xy)), across, down);
}

bool has_map(int map) {
    return map_rows[map * 2].w >= 0.0;
}

// A map of the material at the point, or the value given for a material without it.
vec4 read_map(int map, HaylenFragment f, vec4 missing) {
    vec4 first = map_rows[map * 2];
    vec4 second = map_rows[map * 2 + 1];
    if (first.w < 0.0) {
        return missing;
    }

    vec2 coordinates = transform_coordinates(first, second, f);
    return sample_map(first, second, coordinates, dFdx(coordinates), dFdy(coordinates));
}

// The relief of the height map: the point moves along the texture coordinates that the height map reads, by parallax occlusion, which steps along the view under the surface, down to the height scale where the map is black, until the steps pass below the height of the map, and meets the height between the last two steps. Grazing views take more steps. Every texture and map of the set of coordinates that the height map reads shows the moved point, while the position, the depth and the shadows stay those of the mesh.
HaylenFragment apply_relief(HaylenFragment f) {
    vec4 first = map_rows[kLayerHeight * 2];
    vec4 second = map_rows[kLayerHeight * 2 + 1];
    if (first.w < 0.0 || layer_relief.x <= 0.0) {
        return f;
    }

    bool second_set = mod(second.w, 2.0) > 0.5;
    vec2 coordinates = mesh_coordinates(second, f);
    mat3 frame = haylen_coordinate_frame(f, f.face_normal, coordinates);
    vec3 view = vec3(dot(frame[0], f.view_direction), dot(frame[1], f.view_direction), dot(f.face_normal, f.view_direction));
    float steps = mix(32.0, 8.0, clamp(view.z, 0.0, 1.0));
    // The frame runs up the second coordinate, so the shift down the coordinates goes against the view across and with it up.
    vec2 shift = vec2(-view.x, view.y) / max(view.z, 0.1) * layer_relief.x / steps;
    vec2 turned_across = dFdx(turn_coordinates(first, second, coordinates));
    vec2 turned_down = dFdy(turn_coordinates(first, second, coordinates));

    vec2 previous = coordinates;
    float previous_gap = 0.0;
    vec2 current = coordinates;
    float depth = 0.0;
    float gap = 0.0;
    for (int index = 0; index < 32; ++index) {
        gap = depth - (1.0 - sample_map(first, second, turn_coordinates(first, second, current), turned_across, turned_down).r);
        if (gap >= 0.0 || float(index) >= steps) {
            break;
        }

        previous = current;
        previous_gap = gap;
        current += shift;
        depth += 1.0 / steps;
    }

    float share = previous_gap / min(previous_gap - gap, -1e-6);
    vec2 moved = mix(previous, current, clamp(share, 0.0, 1.0));
    HaylenFragment result = f;
    if (second_set) {
        result.uv1 = moved;
    } else {
        result.uv = moved;
    }
    return result;
}

// The slope of the bump map tilts the normal of the surface, its red from black at the bottom to white at the top of its height in meters, which follows the scale of the instance, so a height map lights its bumps as a normal map does.
vec3 add_bump(HaylenFragment f, vec3 normal) {
    vec4 first = map_rows[kLayerBump * 2];
    vec4 second = map_rows[kLayerBump * 2 + 1];
    vec2 coordinates = transform_coordinates(first, second, f);
    vec2 across = dFdx(coordinates);
    vec2 down = dFdy(coordinates);
    float height = sample_map(first, second, coordinates, across, down).r;
    vec2 rise = vec2(sample_map(first, second, coordinates + across, across, down).r, sample_map(first, second, coordinates + down, across, down).r) - height;
    return haylen_bump_normal(f, normal, rise * (layer_relief.w * f.instance_scale));
}

// The normal of the detail normal map laid over a normal of the world by reoriented normal mapping, in a frame around the normal of the face that both share, so the detail follows the slopes of the normal under it.
vec3 add_detail_normal(HaylenFragment f, vec3 normal) {
    vec4 first = map_rows[kLayerDetailNormal * 2];
    vec4 second = map_rows[kLayerDetailNormal * 2 + 1];
    vec3 tangent_normal = untilt_normal(first, second, read_map(kLayerDetailNormal, f, vec4(0.5, 0.5, 1.0, 1.0)).rgb * 2.0 - 1.0, layer_relief.y);
    vec3 detail = haylen_coordinate_frame(f, f.face_normal, mesh_coordinates(second, f)) * tangent_normal;

    vec3 up = f.face_normal;
    vec3 side = normalize(abs(up.y) < 0.999 ? cross(vec3(0.0, 1.0, 0.0), up) : cross(vec3(1.0, 0.0, 0.0), up));
    mat3 frame = mat3(side, cross(up, side), up);
    vec3 base = vec3(dot(side, normal), dot(frame[1], normal), dot(up, normal)) + vec3(0.0, 0.0, 1.0);
    vec3 laid = vec3(dot(side, detail), dot(frame[1], detail), dot(up, detail)) * vec3(-1.0, -1.0, 1.0);
    return normalize(frame * (base * dot(base, laid) / base.z - laid));
}

// The flakes of the base, round flecks of metal in a grid of cells over the texture coordinates, each in a cell with a share of the cells, a place in its cell and a tilt of its own, as a metallic paint holds them, which spark one by one near the eye and blend into a metal of their share and of a roughness that their tilts widen once a cell grows smaller than a pixel.
void layer_add_flakes(HaylenFragment f, inout HaylenSurface s) {
    vec2 grid = f.uv * layer_flakes.y;
    float footprint = max(length(dFdx(grid)), length(dFdy(grid)));
    vec2 cell = floor(grid);
    uint hashed = layer_hash(uvec2(ivec2(cell) + 65536));
    vec4 random = vec4(uvec4(hashed, hashed >> 8u, hashed >> 16u, hashed >> 24u) & 255u) / 255.0;
    vec2 center = vec2(0.3) + random.zw * 0.4;
    float edge = length(grid - cell - center);
    float inside = random.x < layer_flakes.x ? clamp((0.3 - edge) / max(footprint, 1e-4) + 0.5, 0.0, 1.0) : 0.0;
    float sharp = clamp(2.0 - footprint, 0.0, 1.0);
    float average = layer_flakes.x * 0.28;
    float share = mix(average, inside, sharp);
    mat3 frame = haylen_tangent_frame(f, s.normal);
    uint turned = layer_hash(uvec2(hashed, 2654435769u));
    vec2 tilt = (vec2(uvec2(turned, turned >> 16u) & 65535u) / 65535.0 * 2.0 - 1.0) * layer_flakes.z;
    vec3 flake_normal = normalize(frame * vec3(tilt, 1.0));
    s.base_color = mix(s.base_color, layer_flake_color.rgb, share);
    s.metallic = mix(s.metallic, 1.0, share);
    s.roughness = mix(s.roughness, mix(sqrt(layer_flakes.w * layer_flakes.w + layer_flakes.z), layer_flakes.w, sharp), share);
    s.normal = normalize(mix(s.normal, flake_normal, share * sharp));
}
#endif

#ifdef HAYLEN_LAYERS
// The ramp of a toon surface, a row of shades from the dark side of a light at its left to its bright side at its right, sRGB, which takes the place of the steps of its bands.
#define HAYLEN_TOON_RAMP
vec3 haylen_toon_ramp(float n_dot_l, float bands, float softness) {
    float layer = map_rows[kLayerToonRamp * 2].w;
    if (layer < -0.5) {
        return haylen_toon_steps(n_dot_l, bands, softness);
    }

    float half_texel = 0.5 / float(textureSize(sampler2DArray(map_texture, map_sampler), 0).x);
    float place = clamp(n_dot_l, half_texel, 1.0 - half_texel);
    return haylen_decode_srgb(textureLod(sampler2DArray(map_texture, map_sampler), vec3(place, 0.5, layer), 0.0).rgb);
}
#endif

#ifdef HAYLEN_DISPLAY
// The color of a surface that no light reaches: its base color, times the matcap where the normal of the point points as the camera sees it, or the normal in the world from 0 to 1 along each axis, or how near the point lies along the camera or from it, white at the start of the range and black at its end.
vec3 display_color(HaylenFragment f, HaylenSurface s) {
    vec3 side = normalize(haylen_side_row.xyz);
    vec3 forward = normalize(haylen_depth_row.xyz);
    vec3 up = cross(side, forward);
    vec3 seen_view = vec3(dot(f.view_direction, side), dot(f.view_direction, up), -dot(f.view_direction, forward));
    vec3 seen_normal = vec3(dot(s.normal, side), dot(s.normal, up), -dot(s.normal, forward));
    vec3 ball_side = normalize(vec3(seen_view.z, 0.0, -seen_view.x));
    vec2 place = vec2(dot(ball_side, seen_normal), -dot(cross(seen_view, ball_side), seen_normal)) * 0.495 + 0.5;
    vec3 ball = texture(sampler2D(matcap_texture, matcap_sampler), place).rgb;

    int shown = int(model_numbers.x + 0.5);
    if (shown == kDisplayMatcap) {
        return s.base_color * (model_numbers.w > 0.5 ? haylen_decode_srgb(ball) : ball);
    }
    if (shown == kDisplayNormal) {
        return s.normal * 0.5 + 0.5;
    }
    if (shown == kDisplayDepth || shown == kDisplayDistance) {
        float away = shown == kDisplayDepth ? f.view_depth : distance(haylen_draw_eye, f.world_position);
        return vec3(1.0 - clamp((away - model_numbers.y) * model_numbers.z, 0.0, 1.0));
    }
    return s.base_color;
}
#endif

#if defined(HAYLEN_SIMPLE) || defined(HAYLEN_DISPLAY)
// Lays the sky of the environment on the color of the surface, along the reflection of the view or along the view bent into the surface by its index of refraction, as sharp as its roughness allows.
void show_sky(HaylenFragment f, inout HaylenSurface s) {
    vec3 mirrored = reflect(-f.view_direction, s.normal);
    vec3 bent = refract(-f.view_direction, s.normal, 1.0 / max(s.ior, 1.0));
    vec3 sky = haylen_environment_light(sky_numbers.x > 1.5 ? bent : mirrored, s.roughness);
    vec3 added = vec3(0.0);
    if (sky_numbers.y < 0.5) {
        s.base_color *= mix(vec3(1.0), sky, sky_numbers.z);
    } else if (sky_numbers.y < 1.5) {
        s.base_color *= 1.0 - sky_numbers.z;
        added = sky * sky_numbers.z;
    } else {
        added = sky * sky_numbers.z;
    }
#ifdef HAYLEN_DISPLAY
    s.base_color += added;
#else
    s.emission += added * f.tint.rgb;
#endif
}
#endif

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
#ifdef HAYLEN_EXTENSIONS
    f = apply_relief(f);
#endif
    vec4 result = base_color;
#if defined(HAYLEN_UV) || defined(HAYLEN_PROJECTED)
    TextureReads base_reads = texture_reads(kTextureBaseColor, f);
    for (int index = 0; index < kMostReads; ++index) {
        if (index < base_reads.count) {
            base_reads.samples[index] = textureGrad(sampler2D(base_color_texture, base_color_sampler), base_reads.places[index], base_reads.across[index], base_reads.down[index]);
        }
    }
    vec4 texel = blend_reads(base_reads);
    if (material_settings.y > 0.5) {
        texel.rgb = haylen_decode_srgb(texel.rgb);
    }
    result *= texel;
#endif
#ifdef HAYLEN_COLOR
    result *= f.color;
#endif
#ifdef HAYLEN_EXTENSIONS
    // The detail color brightens or darkens the base around a middle gray of 0.5 in sRGB, which leaves it as it is, and the alpha map scales the alpha by its red.
    if (has_map(kLayerDetailColor)) {
        result.rgb *= haylen_decode_srgb(read_map(kLayerDetailColor, f, vec4(0.5)).rgb) / haylen_decode_srgb(vec3(0.5));
    }
    result.a *= read_map(kLayerAlpha, f, vec4(1.0)).r;
#endif
    s.base_color = result.rgb;
    s.alpha = result.a;
    if (volume.w > 0.5) {
        s.alpha *= 1.0 - clamp((distance(haylen_draw_eye, f.world_position) - volume.y) * volume.z, 0.0, 1.0);
    }
    s.metallic = surface.x;
    s.roughness = surface.y;
    s.emission = emission.rgb;
    s.transmission = transmission.x;
    s.ior = transmission.y;
    s.thickness = transmission.z;
    s.attenuation = transmission.w;
    s.attenuation_color = attenuation.rgb;
    s.refraction = int(attenuation.w + 0.5);
    s.dispersion = volume.x;
#if (defined(HAYLEN_MAPS) && !defined(HAYLEN_DISPLAY)) || (defined(HAYLEN_PROJECTED) && defined(HAYLEN_LIT))
    TextureReads metallic_reads = texture_reads(kTextureMetallicRoughness, f);
    for (int index = 0; index < kMostReads; ++index) {
        if (index < metallic_reads.count) {
            metallic_reads.samples[index] = textureGrad(sampler2D(metallic_roughness_texture, metallic_roughness_sampler), metallic_reads.places[index], metallic_reads.across[index], metallic_reads.down[index]);
        }
    }
    vec4 metallic_roughness = blend_reads(metallic_reads);
    s.metallic *= metallic_roughness.b;
    s.roughness *= metallic_roughness.g;
#endif
#if defined(HAYLEN_MAPS) || (defined(HAYLEN_PROJECTED) && defined(HAYLEN_LIT))
    TextureReads normal_reads = texture_reads(kTextureNormal, f);
    for (int index = 0; index < kMostReads; ++index) {
        if (index < normal_reads.count) {
            normal_reads.samples[index] = textureGrad(sampler2D(normal_texture, normal_sampler), normal_reads.places[index], normal_reads.across[index], normal_reads.down[index]);
        }
    }
    s.normal = read_normal(f, normal_reads);
#endif
#if (defined(HAYLEN_MAPS) && !defined(HAYLEN_DISPLAY)) || (defined(HAYLEN_PROJECTED) && defined(HAYLEN_LIT))
    TextureReads occlusion_reads = texture_reads(kTextureOcclusion, f);
    for (int index = 0; index < kMostReads; ++index) {
        if (index < occlusion_reads.count) {
            occlusion_reads.samples[index] = textureGrad(sampler2D(occlusion_texture, occlusion_sampler), occlusion_reads.places[index], occlusion_reads.across[index], occlusion_reads.down[index]);
        }
    }
    s.occlusion = 1.0 + surface.w * (blend_reads(occlusion_reads).r - 1.0);
    TextureReads emissive_reads = texture_reads(kTextureEmissive, f);
    for (int index = 0; index < kMostReads; ++index) {
        if (index < emissive_reads.count) {
            emissive_reads.samples[index] = textureGrad(sampler2D(emissive_texture, emissive_sampler), emissive_reads.places[index], emissive_reads.across[index], emissive_reads.down[index]);
        }
    }
    vec3 glow = blend_reads(emissive_reads).rgb;
    if (emission.w > 0.5) {
        glow = haylen_decode_srgb(glow);
    }
    s.emission *= glow;
#endif
#ifdef HAYLEN_EXTENSIONS
    if (has_map(kLayerBump)) {
        s.normal = add_bump(f, s.normal);
    }
    if (has_map(kLayerDetailNormal)) {
        s.normal = add_detail_normal(f, s.normal);
    }

    // The light map holds light as RGBM, the color times the alpha times the range of the light map, and takes the place of the light of the sky.
    if (has_map(kLayerLightMap)) {
        vec4 baked = read_map(kLayerLightMap, f, vec4(0.0));
        s.baked_light = vec4(baked.rgb * baked.a * layer_relief.z, 1.0);
    }
#if !defined(HAYLEN_SIMPLE) && !defined(HAYLEN_DISPLAY)
    s.shading = int(model_numbers.x + 0.5);
    s.toon_bands = layer_shading.x;
    s.toon_softness = layer_shading.y;
    s.hair_shift = layer_shading.z;

    // The values of each layer, times the channel of its map that glTF names, or the red of the subsurface and the colors of its color, with the colors of the maps decoded from sRGB.
    s.clearcoat = layer_clearcoat.x * read_map(kLayerClearcoat, f, vec4(1.0)).r;
    s.clearcoat_roughness = layer_clearcoat.y * read_map(kLayerClearcoatRoughness, f, vec4(1.0)).g;
    s.clearcoat_normal = f.face_normal;
    if (has_map(kLayerClearcoatNormal)) {
        vec3 coat_normal = read_map(kLayerClearcoatNormal, f, vec4(0.5, 0.5, 1.0, 1.0)).rgb * 2.0 - 1.0;
        s.clearcoat_normal = haylen_map_normal(f, vec3(coat_normal.xy * layer_clearcoat.z, coat_normal.z));
    }
    s.sheen_color = layer_sheen.rgb * haylen_decode_srgb(read_map(kLayerSheenColor, f, vec4(1.0)).rgb);
    s.sheen_roughness = layer_sheen.w * read_map(kLayerSheenRoughness, f, vec4(1.0)).a;
    s.specular = layer_specular.w * read_map(kLayerSpecular, f, vec4(1.0)).a;
    s.specular_color = layer_specular.rgb * haylen_decode_srgb(read_map(kLayerSpecularColor, f, vec4(1.0)).rgb);
    s.iridescence = layer_iridescence.x * read_map(kLayerIridescence, f, vec4(1.0)).r;
    s.iridescence_ior = layer_iridescence.y;
    s.iridescence_thickness = mix(layer_iridescence.z, layer_iridescence.w, read_map(kLayerIridescenceThickness, f, vec4(1.0)).g);
    vec3 stretch = read_map(kLayerAnisotropy, f, vec4(1.0, 0.5, 1.0, 1.0)).rgb;
    vec2 along = stretch.rg * 2.0 - 1.0;
    along = vec2(layer_anisotropy.y * along.x - layer_anisotropy.z * along.y, layer_anisotropy.z * along.x + layer_anisotropy.y * along.y);
    s.anisotropy = layer_anisotropy.x * stretch.b;
    s.anisotropy_direction = haylen_tangent_frame(f, f.face_normal) * vec3(along, 0.0);
    s.diffuse_transmission = layer_diffuse_transmission.w * read_map(kLayerDiffuseTransmission, f, vec4(1.0)).a;
    s.diffuse_transmission_color = layer_diffuse_transmission.rgb * haylen_decode_srgb(read_map(kLayerDiffuseTransmissionColor, f, vec4(1.0)).rgb);
    s.subsurface = layer_subsurface.w * read_map(kLayerSubsurface, f, vec4(1.0)).r;
    s.subsurface_color = layer_subsurface.rgb * haylen_decode_srgb(read_map(kLayerSubsurfaceColor, f, vec4(1.0)).rgb);
    s.subsurface_radius = layer_subsurface_radius.xyz;
    s.subsurface_anisotropy = layer_subsurface_radius.w;
    s.transmission *= read_map(kLayerTransmission, f, vec4(1.0)).r;
    s.thickness *= read_map(kLayerThickness, f, vec4(1.0)).g;
    s.retroreflection = layer_clearcoat.w * read_map(kLayerRetroreflection, f, vec4(1.0)).r;
    s.transmission_scatter = layer_transmission_scatter.w * read_map(kLayerTransmissionScatter, f, vec4(1.0)).a;
    s.transmission_scatter_color = layer_transmission_scatter.rgb * haylen_decode_srgb(read_map(kLayerTransmissionScatterColor, f, vec4(1.0)).rgb);
    s.transmission_scatter_anisotropy = layer_shading.w;
    if (layer_flakes.x > 0.0) {
        layer_add_flakes(f, s);
    }
#endif
#endif
#ifdef HAYLEN_SIMPLE
    s.shading = int(model_numbers.x + 0.5);
#endif
#ifdef HAYLEN_DISPLAY
    s.base_color = display_color(f, s);
#endif
#if defined(HAYLEN_SIMPLE) || defined(HAYLEN_DISPLAY)
    if (sky_numbers.x > 0.5 && haylen_environment.x > 0.0) {
        show_sky(f, s);
    }
#endif
}
@end

// Unlit surfaces take a texture, vertex colors and a mask, and lit ones also their normals, the textures of their materials, shadows with the soft filters of their lights and the light of the screen, each with and without the layers of their materials, whose maps read texture coordinates through the variants with `uv` or `maps`. Transmissive surfaces read the shadows, the light of the screen and every texture of their material whatever they hold, so they pick only their normals, tangents, textures and vertex colors, the G-buffer takes the normals, the alpha of a mask and the motion, the revealage of weighted transparency the texture and the vertex colors that its alpha reads, the shadow maps the alpha of a mask with the moments of the variance filters, the transmittance map of the shadows the texture and the vertex colors that the color and the alpha of a transparent surface read, with the normals of a volume that focuses caustics, and the mask of outlines what the G-buffer takes but the motion. The blended surfaces of a view whose camera clears only its depth draw with the variants of `additive`, which take what the other view variants take but a mask. The unlit and additive surfaces, the G-buffer, the revealage, the shadow maps, the transmittance map and the mask of outlines also compile with the extensions, whose alpha map, projection, stochastic tiling and relief change the color and the alpha that they read. Each variant of the extensions that reads texture coordinates also compiles with `projected` in their place, for a mesh without them whose textures the projection reads. Each view variant compiles with and without logarithmic depth, and every variant with and without a skin and morph targets, which the shadow maps of depth also take as positions that a compute program bent, with `preskinned`. The views of two eyes that a pass of two views draws at once take every variant of the views, transmissive and `additive` ones among them, the G-buffer of their depth prepass, the revealage and the mask of their outlines again with `stereo`, and the casters of their planar shadows without the moments and the transmittance. A displaced surface compiles for every pass with `displaced`, the extensions, the normals and the texture coordinates of its mesh, which move its vertices, and once lit with every texture of its material, white ones for those it lacks. The cheap models of `simple` and the values of `display` compile only for the views, without transmission, tangents and projections of a mesh without texture coordinates, and with the maps of a material only on a mesh with normals and texture coordinates.
@variants surface3d [uv] [color] [mask] [logdepth] [skin] [morph]
@variants surface3d (extensions) [uv|projected] [color] [mask] [logdepth] [skin] [morph]
@variants surface3d (lit) [uv|maps|normal|normal uv|normal maps|normal tangent maps] [color] [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants surface3d (lit) [maps|normal|normal maps|normal tangent maps] [color] (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth] [skin] [morph]
@variants surface3d (lit) (extensions) [uv|maps|normal|normal uv|normal tangent uv|normal maps|normal tangent maps|projected|normal projected] [color] [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants surface3d (lit) (extensions) [maps|normal|normal maps|normal tangent maps|projected|normal projected] [color] (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth] [skin] [morph]
@variants surface3d (additive) [uv] [color] [logdepth] [skin] [morph]
@variants surface3d (additive) (extensions) [uv|projected] [color] [logdepth] [skin] [morph]
@variants surface3d (additive) (lit) [uv|maps|normal|normal uv|normal maps|normal tangent maps] [color] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants surface3d (additive) (lit) [maps|normal|normal maps|normal tangent maps] [color] (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth] [skin] [morph]
@variants surface3d (additive) (lit) (extensions) [uv|maps|normal|normal uv|normal tangent uv|normal maps|normal tangent maps|projected|normal projected] [color] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants surface3d (additive) (lit) (extensions) [maps|normal|normal maps|normal tangent maps|projected|normal projected] [color] (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth] [skin] [morph]
@variants surface3d (gbuffer) [normal] [mask|uv mask|color mask|uv color mask] [motion] [logdepth] [skin] [morph]
@variants surface3d (gbuffer) (extensions) [normal] [mask|uv mask|color mask|uv color mask|projected mask|projected color mask] [motion] [logdepth] [skin] [morph]
@variants surface3d (reveal) [uv] [color] [logdepth] [skin] [morph]
@variants surface3d (reveal) (extensions) [uv|projected] [color] [logdepth] [skin] [morph]
@variants surface3d (caster) [mask|uv mask|color mask|uv color mask] [skin|morph|skin morph|preskinned] [depthmoments]
@variants surface3d (caster) (extensions) [mask|uv mask|color mask|uv color mask|projected mask|projected color mask] [skin|morph|skin morph|preskinned] [depthmoments]
@variants surface3d (caster) (transmittance) [uv] [color] [skin] [morph]
@variants surface3d (caster) (transmittance) (caustics) [normal] [uv] [color] [skin] [morph]
@variants surface3d (caster) (transmittance) (extensions) [uv|projected] [color] [skin] [morph]
@variants surface3d (caster) (transmittance) (caustics) (extensions) [normal] [uv|projected] [color] [skin] [morph]
@variants surface3d (outline) [normal] [mask|uv mask|color mask|uv color mask] [logdepth] [skin] [morph]
@variants surface3d (outline) (extensions) [normal] [mask|uv mask|color mask|uv color mask|projected mask|projected color mask] [logdepth] [skin] [morph]
@variants surface3d (stereo) [uv] [color] [mask] [logdepth] [skin] [morph]
@variants surface3d (stereo) (extensions) [uv|projected] [color] [mask] [logdepth] [skin] [morph]
@variants surface3d (stereo) (lit) [uv|maps|normal|normal uv|normal maps|normal tangent maps] [color] [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants surface3d (stereo) (lit) (extensions) [uv|maps|normal|normal uv|normal tangent uv|normal maps|normal tangent maps|projected|normal projected] [color] [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants surface3d (stereo) (gbuffer) [normal] [mask|uv mask|color mask|uv color mask] [motion] [logdepth] [skin] [morph]
@variants surface3d (stereo) (gbuffer) (extensions) [normal] [mask|uv mask|color mask|uv color mask|projected mask|projected color mask] [motion] [logdepth] [skin] [morph]
@variants surface3d (stereo) (caster) [mask|uv mask|color mask|uv color mask] [skin] [morph]
@variants surface3d (stereo) (caster) (extensions) [mask|uv mask|color mask|uv color mask|projected mask|projected color mask] [skin] [morph]
@variants surface3d (stereo) (outline) [normal] [mask|uv mask|color mask|uv color mask] [logdepth] [skin] [morph]
@variants surface3d (stereo) (outline) (extensions) [normal] [mask|uv mask|color mask|uv color mask|projected mask|projected color mask] [logdepth] [skin] [morph]
@variants surface3d (stereo) (lit) [maps|normal|normal maps|normal tangent maps] [color] (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth] [skin] [morph]
@variants surface3d (stereo) (lit) (extensions) [maps|normal|normal maps|normal tangent maps|projected|normal projected] [color] (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth] [skin] [morph]
@variants surface3d (stereo) (additive) [uv] [color] [logdepth] [skin] [morph]
@variants surface3d (stereo) (additive) (extensions) [uv|projected] [color] [logdepth] [skin] [morph]
@variants surface3d (stereo) (additive) (lit) [uv|maps|normal|normal uv|normal maps|normal tangent maps] [color] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants surface3d (stereo) (additive) (lit) [maps|normal|normal maps|normal tangent maps] [color] (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth] [skin] [morph]
@variants surface3d (stereo) (additive) (lit) (extensions) [uv|maps|normal|normal uv|normal tangent uv|normal maps|normal tangent maps|projected|normal projected] [color] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants surface3d (stereo) (additive) (lit) (extensions) [maps|normal|normal maps|normal tangent maps|projected|normal projected] [color] (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth] [skin] [morph]
@variants surface3d (stereo) (reveal) [uv] [color] [logdepth] [skin] [morph]
@variants surface3d (stereo) (reveal) (extensions) [uv|projected] [color] [logdepth] [skin] [morph]
@variants surface3d (extensions) (displaced) (normal) (uv) [color] [mask] [logdepth] [skin] [morph]
@variants surface3d (lit) (extensions) (displaced) (normal) (maps) [tangent] [color] [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants surface3d (lit) (extensions) (displaced) (normal) (maps) [tangent] [color] (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth] [skin] [morph]
@variants surface3d (additive) (extensions) (displaced) (normal) (uv) [color] [logdepth] [skin] [morph]
@variants surface3d (additive) (lit) (extensions) (displaced) (normal) (maps) [tangent] [color] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants surface3d (additive) (lit) (extensions) (displaced) (normal) (maps) [tangent] [color] (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth] [skin] [morph]
@variants surface3d (gbuffer) (extensions) (displaced) (normal) (uv) [mask|color mask] [motion] [logdepth] [skin] [morph]
@variants surface3d (reveal) (extensions) (displaced) (normal) (uv) [color] [logdepth] [skin] [morph]
@variants surface3d (caster) (extensions) (displaced) (normal) (uv) [mask|color mask] [skin] [morph] [depthmoments]
@variants surface3d (caster) (transmittance) [caustics] (extensions) (displaced) (normal) (uv) [color] [skin] [morph]
@variants surface3d (outline) (extensions) (displaced) (normal) (uv) [mask|color mask] [logdepth] [skin] [morph]
@variants surface3d (stereo) (extensions) (displaced) (normal) (uv) [color] [mask] [logdepth] [skin] [morph]
@variants surface3d (stereo) (lit) (extensions) (displaced) (normal) (maps) [tangent] [color] [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants surface3d (stereo) (lit) (extensions) (displaced) (normal) (maps) [tangent] [color] (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth] [skin] [morph]
@variants surface3d (stereo) (additive) (extensions) (displaced) (normal) (uv) [color] [logdepth] [skin] [morph]
@variants surface3d (stereo) (additive) (lit) (extensions) (displaced) (normal) (maps) [tangent] [color] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants surface3d (stereo) (additive) (lit) (extensions) (displaced) (normal) (maps) [tangent] [color] (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth] [skin] [morph]
@variants surface3d (stereo) (gbuffer) (extensions) (displaced) (normal) (uv) [mask|color mask] [motion] [logdepth] [skin] [morph]
@variants surface3d (stereo) (reveal) (extensions) (displaced) (normal) (uv) [color] [logdepth] [skin] [morph]
@variants surface3d (stereo) (caster) (extensions) (displaced) (normal) (uv) [mask|color mask] [skin] [morph]
@variants surface3d (stereo) (outline) (extensions) (displaced) (normal) (uv) [mask|color mask] [logdepth] [skin] [morph]
@variants surface3d (lit) (simple) [maps|normal|normal uv|normal maps|extensions normal maps|extensions displaced normal maps] [color] [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants surface3d (additive) (lit) (simple) [maps|normal|normal uv|normal maps|extensions normal maps|extensions displaced normal maps] [color] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants surface3d (display) [maps|normal|normal uv|normal maps|extensions normal maps|extensions displaced normal maps] [color] [mask] [logdepth] [skin] [morph]
@variants surface3d (additive) (display) [maps|normal|normal uv|normal maps|extensions normal maps|extensions displaced normal maps] [color] [logdepth] [skin] [morph]
@variants surface3d (stereo) (lit) (simple) [maps|normal|normal uv|normal maps|extensions normal maps|extensions displaced normal maps] [color] [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants surface3d (stereo) (additive) (lit) (simple) [maps|normal|normal uv|normal maps|extensions normal maps|extensions displaced normal maps] [color] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants surface3d (stereo) (display) [maps|normal|normal uv|normal maps|extensions normal maps|extensions displaced normal maps] [color] [mask] [logdepth] [skin] [morph]
@variants surface3d (stereo) (additive) (display) [maps|normal|normal uv|normal maps|extensions normal maps|extensions displaced normal maps] [color] [logdepth] [skin] [morph]
