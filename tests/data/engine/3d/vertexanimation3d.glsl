// The surface of a crowd on the surface contract of `haylen/3d/surface3d.glsl`, whose instances each play a clip of a `graphics3d::VertexAnimation3D` at their own time, as people of a stadium, birds of a flock or fish of a school do. Its color is its base color times its texture, the colors of its vertices and the tint of its instance, and the alpha of the texture cuts it.
@include haylen/3d/surface3d.glsl
@include haylen/3d/vertexanimation3d.glsl

@block surface_vertex
@include_block haylen_vertex_animation3d

void haylen_vertex(inout HaylenVertex v) {
    haylen_vertex_animation(v);
}
@end

@block surface_fragment
// The material of the surface: its base color in linear light, the light it gives off, in linear light, and its roughness and metallic share, with 1 in the third number when its base color texture holds sRGB values that the sampler does not decode, and the two rows that turn the texture coordinates of that texture, with 1 in the fourth number of the second row when it reads the second ones.
layout(binding=6) uniform vertexanimation3d_material {
    vec4 crowd_color;
    vec4 crowd_emission;
    vec4 crowd_settings;
    vec4 crowd_rows[2];
};

#ifdef HAYLEN_UV
layout(binding=0) uniform texture2D crowd_texture;
layout(binding=0) uniform sampler crowd_sampler;
#endif

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    vec4 color = crowd_color * f.color;
#ifdef HAYLEN_UV
    vec3 place = vec3(crowd_rows[1].w > 0.5 ? f.uv1 : f.uv, 1.0);
    vec4 texel = texture(sampler2D(crowd_texture, crowd_sampler), vec2(dot(crowd_rows[0].xyz, place), dot(crowd_rows[1].xyz, place)));
    if (crowd_settings.z > 0.5) {
        texel.rgb = haylen_decode_srgb(texel.rgb);
    }
    color *= texel;
#endif
    s.base_color = color.rgb;
    s.alpha = color.a;
    s.roughness = crowd_settings.x;
    s.metallic = crowd_settings.y;
    s.emission = crowd_emission.rgb;
}
@end

// A crowd is lit or unlit, with or without normals, texture coordinates and vertex colors, cut by its mask or drawn whole, in the views with the soft filters of the shadows of their lights, the G-buffer, the mask of outlines and the shadow maps with the moments of the variance filters, and casts into the transmittance map of the shadows when it blends, and a blended crowd draws with the variants of `additive` in a view whose camera clears only its depth. A crowd in the views of two eyes that a pass of two views draws at once takes every variant of the views, `additive` ones among them, of the G-buffer of their depth prepass, of the mask of their outlines and of the casters of their planar shadows again with `stereo`.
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
