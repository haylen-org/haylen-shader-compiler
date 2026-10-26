// The surface of trails and ribbons on the surface contract of `haylen/3d/surface3d.glsl`: a strip whose vertices lie in pairs on the line of the trail, each pair turned across the line toward the camera by the half width in the fourth number of its tangent, whose first three numbers give the direction of the line, so the strip always shows its face, or already placed across its alignment with a half width of 0. Its color is its vertex colors times its texture, stretched along the trail by the first texture coordinate, and part of its light adds to what lies behind it. The second texture coordinate is 0 on one side and 1 on the other.
@include haylen/3d/surface3d.glsl

@block surface_vertex
void haylen_vertex(inout HaylenVertex v) {
    // A strip that lies across its alignment comes with its sides in place and a half width of 0, and keeps the normal of its vertices. A mirrored strip has a negative width, which swaps its sides, so its face still points at the camera.
    float half_width = v.world_tangent.w * length(v.model[0].xyz);
    if (half_width == 0.0) {
        return;
    }

    vec3 along = v.world_tangent.xyz;
    vec3 toward = v.eye - v.world_position;
    vec3 across = cross(along, toward);
    float length_squared = dot(across, across);
    if (length_squared > 1e-12) {
        float side = v.uv.y * 2.0 - 1.0;
        v.world_position += across * inversesqrt(length_squared) * side * half_width;
    }
    v.world_normal = dot(toward, toward) > 1e-8 ? normalize(toward) : v.world_normal;
}
@end

@block surface_fragment
// The material of the trail: the color that multiplies its vertex colors and texture in linear light, then the share of its light that adds to what lies behind it, 1 when the texture holds sRGB values that the sampler does not decode, and how many times the texture repeats along one unit of the first texture coordinate.
layout(binding=6) uniform trail3d_material {
    vec4 trail_color;
    vec4 trail_settings;
};

layout(binding=0) uniform texture2D trail_texture;
layout(binding=0) uniform sampler trail_sampler;

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    vec4 texel = texture(sampler2D(trail_texture, trail_sampler), vec2(f.uv.x * trail_settings.z, f.uv.y));
    if (trail_settings.y > 0.5) {
        texel.rgb = haylen_decode_srgb(texel.rgb);
    }
    vec4 color = trail_color * texel * f.color;
    s.base_color = color.rgb;
    s.alpha = color.a;
    s.roughness = 1.0;
    s.additive = trail_settings.x;
}
@end

// A trail takes the normals, tangents, texture coordinates and colors of its strip, lit or unlit with the soft filters of the shadows of their lights, soft or with hard edges, in the mask of outlines and in the transmittance map of the shadows, and with the variants of `additive` in a view whose camera clears only its depth. A trail in the views of two eyes that a pass of two views draws at once takes every variant of the views, soft and `additive` ones among them, of the revealage and of the mask of their outlines again with `stereo`.
@variants surface3d (lit) (normal) (tangent) (uv) (color) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [soft] [logdepth]
@variants surface3d (normal) (tangent) (uv) (color) [soft] [logdepth]
@variants surface3d (additive) (lit) (normal) (tangent) (uv) (color) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [soft] [logdepth]
@variants surface3d (additive) (normal) (tangent) (uv) (color) [soft] [logdepth]
@variants surface3d (reveal) (normal) (tangent) (uv) (color) [logdepth]
@variants surface3d (outline) (normal) (tangent) (uv) (color) [logdepth]
@variants surface3d (caster) (transmittance) (normal) (tangent) (uv) (color)
@variants surface3d (stereo) (lit) (normal) (tangent) (uv) (color) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [soft] [logdepth]
@variants surface3d (stereo) (normal) (tangent) (uv) (color) [soft] [logdepth]
@variants surface3d (stereo) (outline) (normal) (tangent) (uv) (color) [logdepth]
@variants surface3d (stereo) (additive) (lit) (normal) (tangent) (uv) (color) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [soft] [logdepth]
@variants surface3d (stereo) (additive) (normal) (tangent) (uv) (color) [soft] [logdepth]
@variants surface3d (stereo) (reveal) (normal) (tangent) (uv) (color) [logdepth]
