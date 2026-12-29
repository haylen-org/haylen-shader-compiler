// The surface of a mesh that bends along a curve on the surface contract of `haylen/3d/surface3d.glsl`, such as a pipe, a rope, a road or the wagons of a train, which `graphics3d.setBend` lays onto a curve without changing the mesh, so one mesh follows many curves and moves along them for the cost of a few numbers. Its color is its base color times its texture and the colors of its vertices.
@include haylen/3d/surface3d.glsl
@include haylen/3d/bend3d.glsl

@block surface_vertex
@include_block haylen_bend3d

void haylen_vertex(inout HaylenVertex v) {
    haylen_bend(v);
}
@end

@block surface_fragment
// The material of the surface: its base color in linear light, then its roughness, its metallic share and 1 when its texture holds sRGB values that the sampler does not decode.
layout(binding=6) uniform bend3d_material {
    vec4 bend_color;
    vec4 bend_settings;
};

#ifdef HAYLEN_UV
layout(binding=0) uniform texture2D bend_texture;
layout(binding=0) uniform sampler bend_sampler;
#endif

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    vec4 color = bend_color * f.color;
#ifdef HAYLEN_UV
    vec4 texel = texture(sampler2D(bend_texture, bend_sampler), f.uv);
    if (bend_settings.z > 0.5) {
        texel.rgb = haylen_decode_srgb(texel.rgb);
    }
    color *= texel;
#endif
    s.base_color = color.rgb;
    s.alpha = color.a;
    s.roughness = bend_settings.x;
    s.metallic = bend_settings.y;
}
@end

// A bent mesh is lit or unlit, with or without normals, texture coordinates and vertex colors, cut by its mask or drawn whole, in the same passes as foliage: the views with the soft filters of the shadows of their lights, the G-buffer, the mask of outlines, the shadow maps with the moments of the variance filters, the transmittance map of the shadows when it blends, the views whose camera clears only its depth and the views of two eyes that a pass of two views draws at once.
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
