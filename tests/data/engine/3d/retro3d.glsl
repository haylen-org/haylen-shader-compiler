// The surface of an old console on the surface contract of `haylen/3d/surface3d.glsl`: the vertices of the mesh land on a coarse grid of the view, so its edges tremble as the camera moves, and its texture stretches over each triangle without perspective, so it swims as the triangles turn. Its color is its base color times its texture and the colors of its vertices.
@include haylen/3d/surface3d.glsl

@block surface_vertex
// The cells of the grid across and down the view that the vertices land on, 0 for vertices that stay where they are, then how far the texture leaves its perspective, from 0 for none of it to 1 for all of it.
layout(binding=1) uniform retro3d_grid {
    vec4 retro_grid;
};

// The shadow maps and the masks of light draw the mesh as it is, since their grid is not the one of the view.
void haylen_vertex(inout HaylenVertex v) {
    v.custom0 = vec4(v.uv, 1.0, 0.0);
#ifndef HAYLEN_CASTER
    mat4 projection = v.previous ? haylen_previous_view_projection : haylen_view_projection;
    vec4 clip = projection * vec4(v.world_position, 1.0);
    if (clip.w <= 0.0001) {
        return;
    }

    // The vertex moves in the plane that faces the camera, which keeps its depth.
    if (retro_grid.x > 0.0 && retro_grid.y > 0.0) {
        vec2 cells = retro_grid.xy * 0.5;
        vec2 place = clip.xy / clip.w;
        vec2 change = (floor(place * cells + 0.5) / cells - place) * clip.w;
        mat2 axes = mat2((projection * vec4(v.right, 0.0)).xy, (projection * vec4(v.up, 0.0)).xy);
        vec2 along = inverse(axes) * change;
        v.world_position += v.right * along.x + v.up * along.y;
    }

    // The coordinates times the depth of the vertex, over that depth in the fragment stage, undo the perspective of the interpolation.
    float depth = mix(1.0, clip.w, retro_grid.z);
    v.custom0 = vec4(v.uv * depth, depth, 0.0);
#endif
}
@end

@block surface_fragment
// The material of the surface: its base color in linear light, then its roughness, its metallic share and 1 when its texture holds sRGB values that the sampler does not decode.
layout(binding=6) uniform retro3d_material {
    vec4 retro_color;
    vec4 retro_settings;
};

#ifdef HAYLEN_UV
layout(binding=0) uniform texture2D retro_texture;
layout(binding=0) uniform sampler retro_sampler;
#endif

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    vec4 color = retro_color * f.color;
#ifdef HAYLEN_UV
    vec4 texel = texture(sampler2D(retro_texture, retro_sampler), f.custom0.xy / f.custom0.z);
    if (retro_settings.z > 0.5) {
        texel.rgb = haylen_decode_srgb(texel.rgb);
    }
    color *= texel;
#endif
    s.base_color = color.rgb;
    s.alpha = color.a;
    s.roughness = retro_settings.x;
    s.metallic = retro_settings.y;
}
@end

// A mesh of the old console, skinned or not, is lit or unlit, with or without normals, texture coordinates and vertex colors, cut by its mask or drawn whole, in the passes of a bent mesh, which `bend3d.glsl` describes.
@variants surface3d (lit) [normal] [uv] [color] [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin]
@variants surface3d [uv] [color] [mask] [logdepth] [skin]
@variants surface3d (additive) (lit) [normal] [uv] [color] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin]
@variants surface3d (additive) [uv] [color] [logdepth] [skin]
@variants surface3d (gbuffer) [normal] [uv] [color] [mask] [motion] [logdepth] [skin]
@variants surface3d (caster) [uv] [color] [mask] [depthmoments] [skin|preskinned]
@variants surface3d (caster) (transmittance) [uv] [color] [skin]
@variants surface3d (outline) [normal] [uv] [color] [mask] [logdepth] [skin]
@variants surface3d (stereo) (lit) [normal] [uv] [color] [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin]
@variants surface3d (stereo) [uv] [color] [mask] [logdepth] [skin]
@variants surface3d (stereo) (gbuffer) [normal] [uv] [color] [mask] [motion] [logdepth] [skin]
@variants surface3d (stereo) (caster) [uv] [color] [mask] [skin]
@variants surface3d (stereo) (outline) [normal] [uv] [color] [mask] [logdepth] [skin]
@variants surface3d (stereo) (additive) (lit) [normal] [uv] [color] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin]
@variants surface3d (stereo) (additive) [uv] [color] [logdepth] [skin]
