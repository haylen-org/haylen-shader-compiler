// The standard surface of 3D, the surface shader of every material without a shader of its own, on the surface contract of `haylen/surface3d.glsl`: its base color times its base color texture and the colors of the vertices, and for a lit surface the metallic and roughness model of glTF with its textures, its emission and its transmission. Besides the features of the contract, the renderer compiles it with `HAYLEN_MAPS` for a lit surface with texture coordinates that reads the metallic and roughness, normal, occlusion and emissive textures of its material, while `HAYLEN_UV` means a base color texture.
@feature maps HAYLEN_MAPS HAYLEN_UV
@include haylen/surface3d.glsl

@block surface_vertex
void haylen_vertex(inout HaylenVertex v) {
}
@end

@block surface_fragment
// The material of the surface: the base color in linear light, the settings, of which the second number is 1 when the base color texture holds sRGB values that the sampler does not decode, the surface: the metallic share, the roughness, the scale of the normal texture and the strength of the occlusion texture, and the emission in linear light times its strength, with 1 in its last number when the emissive texture holds sRGB values that the sampler does not decode, the transmission: its share, the index of refraction, the thickness in meters and 1 over the attenuation distance, and the attenuation color in linear light with the refraction of the volume, `kHaylenRefractionThin`, `kHaylenRefractionSphere` or `kHaylenRefractionPlanar`.
layout(binding=6) uniform mesh3d_material {
    vec4 base_color;
    vec4 material_settings;
    vec4 surface;
    vec4 emission;
    vec4 transmission;
    vec4 attenuation;
};

#ifdef HAYLEN_UV
layout(binding=0) uniform texture2D base_color_texture;
layout(binding=0) uniform sampler base_color_sampler;
#endif
#ifdef HAYLEN_MAPS
// The metallic share in the blue channel and the roughness in the green one, the normal in the space of the tangents, the occlusion in the red channel and the emission, each of which the renderer replaces with a white texture that changes nothing when the material has none.
layout(binding=1) uniform texture2D metallic_roughness_texture;
layout(binding=1) uniform sampler metallic_roughness_sampler;
layout(binding=2) uniform texture2D normal_texture;
layout(binding=2) uniform sampler normal_sampler;
layout(binding=3) uniform texture2D occlusion_texture;
layout(binding=3) uniform sampler occlusion_sampler;
layout(binding=4) uniform texture2D emissive_texture;
layout(binding=4) uniform sampler emissive_sampler;
#endif

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    vec4 result = base_color;
#ifdef HAYLEN_UV
    vec4 texel = texture(sampler2D(base_color_texture, base_color_sampler), f.uv);
    if (material_settings.y > 0.5) {
        texel.rgb = haylen_decode_srgb(texel.rgb);
    }
    result *= texel;
#endif
#ifdef HAYLEN_COLOR
    result *= f.color;
#endif
    s.base_color = result.rgb;
    s.alpha = result.a;
    s.metallic = surface.x;
    s.roughness = surface.y;
    s.emission = emission.rgb;
    s.transmission = transmission.x;
    s.ior = transmission.y;
    s.thickness = transmission.z;
    s.attenuation = transmission.w;
    s.attenuation_color = attenuation.rgb;
    s.refraction = int(attenuation.w + 0.5);
#ifdef HAYLEN_MAPS
    vec4 metallic_roughness = texture(sampler2D(metallic_roughness_texture, metallic_roughness_sampler), f.uv);
    s.metallic *= metallic_roughness.b;
    s.roughness *= metallic_roughness.g;
    vec3 tangent_normal = texture(sampler2D(normal_texture, normal_sampler), f.uv).rgb * 2.0 - 1.0;
    s.normal = haylen_map_normal(f, vec3(tangent_normal.xy * surface.z, tangent_normal.z));
    s.occlusion = 1.0 + surface.w * (texture(sampler2D(occlusion_texture, occlusion_sampler), f.uv).r - 1.0);
    vec3 glow = texture(sampler2D(emissive_texture, emissive_sampler), f.uv).rgb;
    if (emission.w > 0.5) {
        glow = haylen_decode_srgb(glow);
    }
    s.emission *= glow;
#endif
}
@end

// Unlit surfaces take a texture, vertex colors and a mask, and lit ones also their normals, the textures of their materials, shadows with the soft filters of their lights and the light of the screen. Transmissive surfaces read the shadows, the light of the screen and every texture of their material whatever they hold, so they pick only their normals, tangents, textures and vertex colors, the G-buffer takes the normals, the alpha of a mask and the motion, the revealage of weighted transparency the texture and the vertex colors that its alpha reads, the shadow maps the alpha of a mask with the moments of the variance filters, the transmittance map of the shadows the texture and the vertex colors that the color and the alpha of a transparent surface read, and the mask of outlines what the G-buffer takes but the motion. Each view variant compiles with and without logarithmic depth, and every variant with and without a skin and morph targets.
@variants surface3d [uv] [color] [mask] [logdepth] [skin] [morph]
@variants surface3d (lit) [uv|maps|normal|normal uv|normal maps|normal tangent maps] [color] [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants surface3d (lit) [maps|normal|normal maps|normal tangent maps] [color] (shadows) [pcss] [moments] (occlusion) (transmission) [logdepth] [skin] [morph]
@variants surface3d (gbuffer) [normal] [mask|uv mask|color mask|uv color mask] [motion] [logdepth] [skin] [morph]
@variants surface3d (reveal) [uv] [color] [logdepth] [skin] [morph]
@variants surface3d (caster) [mask|uv mask|color mask|uv color mask] [skin] [morph] [moments]
@variants surface3d (caster) (transmittance) [uv] [color] [skin] [morph]
@variants surface3d (outline) [normal] [mask|uv mask|color mask|uv color mask] [logdepth] [skin] [morph]
