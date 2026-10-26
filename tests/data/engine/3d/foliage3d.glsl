// The surface of grass, bushes and trees on the surface contract of `haylen/3d/surface3d.glsl`, which bends in the wind of its material: each vertex sways along the wind by the square of its height over its bend height, as a stem bends more toward its tip, with gusts that roll across the world and a flutter of the leaves, so a batch of copies moves as a field does. Its color is its base color times its texture and the colors of its vertices, and the alpha of the texture cuts its leaves.
@include haylen/3d/surface3d.glsl

@block surface_vertex
// The wind of the material: its direction on the ground with its strength in meters at the bend height, then its frequency in waves per second, the length of its gusts in meters, the share of the flutter of the leaves and the bend height in meters, the height in the space of the mesh where the sway reaches its strength, and up to 4 benders, such as characters that walk through the grass, each the center of a sphere in the world with its radius in meters, 0 for none, which push the stems inside it away from its center.
layout(binding=1) uniform foliage3d_wind {
    vec4 wind_direction;
    vec4 wind_settings;
    vec4 wind_benders[4];
};

void haylen_vertex(inout HaylenVertex v) {
    float bend = clamp(v.object_position.y / max(wind_settings.w, 1e-3), 0.0, 1.0);
    bend *= bend;

    // The gusts roll along the wind over the ground, and each copy, placed by its own matrix, takes the gust where it stands, so a field sways in waves.
    vec3 root = v.model[3].xyz;
    float along = dot(root.xz, wind_direction.xz) / max(wind_settings.y, 1e-3);
    float gust = sin(6.2831853 * (v.time * wind_settings.x - along)) * 0.5 + 0.5;
    float sway = wind_direction.w * bend * (0.35 + 0.65 * gust);
    float flutter = sin(v.time * wind_settings.x * 9.0 + dot(v.world_position, vec3(3.1, 1.7, 2.3))) * wind_settings.z * bend * wind_direction.w;
    v.world_position += wind_direction.xyz * sway + vec3(0.0, flutter, 0.0) * 0.25 + v.world_normal * flutter * 0.25;

    // A bender pushes the stems away from its center on the ground and down, by how deep the root stands inside its sphere.
    for (int index = 0; index < 4; ++index) {
        vec4 bender = wind_benders[index];
        if (bender.w > 0.0) {
            vec2 away = root.xz - bender.xz;
            float distance = length(away);
            float push = clamp(1.0 - distance / bender.w, 0.0, 1.0) * bend;
            vec2 side = distance > 1e-4 ? away / distance : vec2(0.0);
            v.world_position += vec3(side.x, -0.5, side.y) * push * wind_settings.w;
        }
    }
}
@end

@block surface_fragment
// The material of the surface: its base color in linear light, and its roughness with 1 in its second number when its base color texture holds sRGB values that the sampler does not decode.
layout(binding=6) uniform foliage3d_material {
    vec4 foliage_color;
    vec4 foliage_settings;
};

#ifdef HAYLEN_UV
layout(binding=0) uniform texture2D foliage_texture;
layout(binding=0) uniform sampler foliage_sampler;
#endif

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    vec4 color = foliage_color * f.color;
#ifdef HAYLEN_UV
    vec4 texel = texture(sampler2D(foliage_texture, foliage_sampler), f.uv);
    if (foliage_settings.y > 0.5) {
        texel.rgb = haylen_decode_srgb(texel.rgb);
    }
    color *= texel;
#endif
    s.base_color = color.rgb;
    s.alpha = color.a;
    s.roughness = foliage_settings.x;
}
@end

// Foliage is lit or unlit, with or without normals, texture coordinates and vertex colors, cut by its mask or drawn whole, in the views with the soft filters of the shadows of their lights, the G-buffer, the mask of outlines and the shadow maps with the moments of the variance filters, and casts into the transmittance map of the shadows when it blends, and blended foliage draws with the variants of `additive` in a view whose camera clears only its depth. Foliage in the views of two eyes that a pass of two views draws at once takes every variant of the views, `additive` ones among them, of the G-buffer of their depth prepass, of the mask of their outlines and of the casters of their planar shadows again with `stereo`.
@variants surface3d (lit) [normal] [uv] [color] [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth]
@variants surface3d [uv] [color] [mask] [logdepth]
@variants surface3d (additive) (lit) [normal] [uv] [color] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth]
@variants surface3d (additive) [uv] [color] [logdepth]
@variants surface3d (gbuffer) [normal] [uv] [color] [mask] [motion] [logdepth]
@variants surface3d (caster) [uv] [color] [mask] [depthmoments]
@variants surface3d (caster) (transmittance) [uv] [color]
@variants surface3d (outline) [normal] [uv] [color] [mask] [logdepth]
@variants surface3d (stereo) (lit) [normal] [uv] [color] [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth]
@variants surface3d (stereo) [uv] [color] [mask] [logdepth]
@variants surface3d (stereo) (gbuffer) [normal] [uv] [color] [mask] [motion] [logdepth]
@variants surface3d (stereo) (caster) [uv] [color] [mask]
@variants surface3d (stereo) (outline) [normal] [uv] [color] [mask] [logdepth]
@variants surface3d (stereo) (additive) (lit) [normal] [uv] [color] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth]
@variants surface3d (stereo) (additive) [uv] [color] [logdepth]
