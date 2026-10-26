// The surface of the text of `graphics3d::Text3D` on the surface contract of `haylen/3d/surface3d.glsl`: the glyphs of a block of text on flat quads that stay in place or turn toward the camera, from the distance field of a font or from an image, such as the picture of an emoji. The color of each vertex is that of its glyph in linear light.
@include haylen/3d/surface3d.glsl
@include haylen/3d/billboard3d.glsl

@block surface_vertex
@include_block haylen_billboard3d

// How the text faces the camera in the first number, as `haylen_billboard` takes it, and 1 in the second for a size in points of the screen.
layout(binding=1) uniform text3d_billboard {
    vec4 text_facing;
};

void haylen_vertex(inout HaylenVertex v) {
    haylen_billboard(v, text_facing.x, text_facing.y > 0.5);

    // The second texture coordinates hold the corner and the size of the glyph in its page, each as two whole numbers of 12 bits in one float, which only the vertex stage reads whole.
    ivec2 packed = ivec2(v.uv1 + 0.5);
    v.custom0 = vec4(ivec4(packed.x & 4095, packed.x >> 12, packed.y & 4095, packed.y >> 12));
}
@end

@block surface_fragment
// How the glyphs of a page draw: the distance by which their outline or their glow grows past their edge and the softness of that edge, both in units of the distance field, the distance in texels by which a synthetic bold spreads each glyph to both sides, and how much the field changes over a texel. The settings hold 1 in their first number for a page of images, with 1 in the second when it holds sRGB values that the sampler does not decode and 1 in the third for images that draw as a silhouette in the color of their vertices, such as the shadow of an emoji.
layout(binding=6) uniform text3d_material {
    vec4 text_style;
    vec4 text_settings;
};

layout(binding=0) uniform texture2D text_page;
layout(binding=0) uniform sampler text_sampler;

// The distance field of the glyph at a point in texels from its corner, blended from the four texels around the point, kept inside the glyph, so no neighbor of the page bleeds in.
float text3d_field(vec2 point, ivec4 texels) {
    vec2 inside = clamp(point, vec2(0.5), vec2(texels.zw) - 0.5) - 0.5;
    ivec2 cell = ivec2(floor(inside));
    vec2 share = inside - vec2(cell);
    ivec2 first = texels.xy + cell;
    ivec2 second = min(first + 1, texels.xy + texels.zw - 1);
    float top_left = texelFetch(sampler2D(text_page, text_sampler), first, 0).r;
    float top_right = texelFetch(sampler2D(text_page, text_sampler), ivec2(second.x, first.y), 0).r;
    float bottom_left = texelFetch(sampler2D(text_page, text_sampler), ivec2(first.x, second.y), 0).r;
    float bottom_right = texelFetch(sampler2D(text_page, text_sampler), second, 0).r;
    return mix(mix(top_left, top_right, share.x), mix(bottom_left, bottom_right, share.x), share.y);
}

// The share of a point that a glyph covers. The edge fades over a pixel of the screen, which covers more texels the farther or the more turned away the text is, up to the reach of the field, so far text fades into its color instead of breaking up.
float text3d_coverage(vec2 point, ivec4 texels) {
    float footprint = 0.5 * (length(dFdx(point)) + length(dFdy(point)));
    float smoothing = clamp(footprint * text_style.w * 0.7, 0.0001, 0.4375);
    float distance = 0.0;
    if (text_style.z > 0.0) {
        vec2 spread = vec2(text_style.z, 0.0);
        distance = max(text3d_field(point - spread, texels), text3d_field(point + spread, texels));
    } else {
        distance = text3d_field(point, texels);
    }

    float reach = text_style.x + text_style.y;
    float room = 0.4375 - smoothing;
    float fit = reach > room ? room / reach : 1.0;
    float edge = 0.5 - text_style.x * fit;
    float blur = smoothing + text_style.y * fit;
    return smoothstep(edge - blur, edge + blur, distance);
}

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    s.roughness = 1.0;
    s.base_color = f.color.rgb;
    if (text_settings.x > 0.5) {
        vec4 texel = texture(sampler2D(text_page, text_sampler), f.uv);
        if (text_settings.y > 0.5) {
            texel.rgb = haylen_decode_srgb(texel.rgb);
        }
        s.base_color *= text_settings.z > 0.5 ? vec3(1.0) : texel.rgb;
        s.alpha = texel.a * f.color.a;
        return;
    }

    s.alpha = f.color.a * text3d_coverage(f.uv, ivec4(f.custom0 + 0.5));
}
@end

@variants surface3d (lit) (normal) (uv) (color) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth]
@variants surface3d (uv) (color) [logdepth]
@variants surface3d (gbuffer) (normal) (uv) (color) [motion] [logdepth]
@variants surface3d (reveal) (uv) (color) [logdepth]
@variants surface3d (caster) (uv) (color) [depthmoments]
@variants surface3d (caster) (transmittance) (uv) (color)
@variants surface3d (outline) (normal) (uv) (color) [logdepth]
@variants surface3d (stereo) (lit) (normal) (uv) (color) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth]
@variants surface3d (stereo) (uv) (color) [logdepth]
@variants surface3d (stereo) (gbuffer) (normal) (uv) (color) [motion] [logdepth]
@variants surface3d (stereo) (reveal) (uv) (color) [logdepth]
@variants surface3d (stereo) (caster) (uv) (color)
@variants surface3d (stereo) (outline) (normal) (uv) (color) [logdepth]
