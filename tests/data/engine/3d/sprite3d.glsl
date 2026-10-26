// The surface of the sprites of `graphics3d::Sprite3D` on the surface contract of `haylen/3d/surface3d.glsl`: the frame of a texture on a flat quad that stays in place or turns toward the camera.
@include haylen/3d/surface3d.glsl
@include haylen/3d/billboard3d.glsl

@block surface_vertex
@include_block haylen_billboard3d

// How the sprite faces the camera in the first number, as `haylen_billboard` takes it, and 1 in the second for a size in points of the screen.
layout(binding=1) uniform sprite3d_billboard {
    vec4 sprite_facing;
};

void haylen_vertex(inout HaylenVertex v) {
    haylen_billboard(v, sprite_facing.x, sprite_facing.y > 0.5);

    // Each instance gives the corner and the size of its frame in the texture, so the sprites of one sheet share their quad and their material.
    v.uv = v.custom_data.xy + v.uv * v.custom_data.zw;
}
@end

@block surface_fragment
// The settings hold 1 in their first number when the texture holds sRGB values that the sampler does not decode, and 1 in the second for the texture of a render target, whose colors a draw left multiplied by their alpha.
layout(binding=6) uniform sprite3d_material {
    vec4 sprite_settings;
};

layout(binding=0) uniform texture2D sprite3d_texture;
layout(binding=0) uniform sampler sprite3d_sampler;

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    vec4 texel = texture(sampler2D(sprite3d_texture, sprite3d_sampler), f.uv);
    if (sprite_settings.y > 0.5) {
        texel.rgb /= max(texel.a, 1.0 / 255.0);
    }
    if (sprite_settings.x > 0.5) {
        texel.rgb = haylen_decode_srgb(texel.rgb);
    }
    s.base_color = texel.rgb;
    s.alpha = texel.a;
    s.roughness = 1.0;
}
@end

@variants surface3d (lit) (normal) (uv) [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth]
@variants surface3d (uv) [mask] [logdepth]
@variants surface3d (gbuffer) (normal) (uv) [mask] [motion] [logdepth]
@variants surface3d (reveal) (uv) [logdepth]
@variants surface3d (caster) (uv) [mask] [depthmoments]
@variants surface3d (caster) (transmittance) (uv)
@variants surface3d (outline) (normal) (uv) [mask] [logdepth]
@variants surface3d (stereo) (lit) (normal) (uv) [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth]
@variants surface3d (stereo) (uv) [mask] [logdepth]
@variants surface3d (stereo) (gbuffer) (normal) (uv) [mask] [motion] [logdepth]
@variants surface3d (stereo) (reveal) (uv) [logdepth]
@variants surface3d (stereo) (caster) (uv) [mask]
@variants surface3d (stereo) (outline) (normal) (uv) [mask] [logdepth]
