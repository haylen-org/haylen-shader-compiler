// The surface of fur, carpets and moss on the surface contract of `haylen/3d/surface3d.glsl`, which draws a mesh in the shells of its material, from the skin outward along its normals: each shell cuts a slice of the strands, which grow one in each cell of a grid over the texture coordinates and thin toward their tips, so the slices read as hairs. The strands hang by gravity, lean in the wind of the scene, which the renderer keeps as the parameters `haylen_wind`, and part around its benders, and they reflect the lights as hair does.
@include haylen/3d/surface3d.glsl

@block surface_vertex
// The wind of the scene, as `Wind3D` writes it into the parameters of the renderer: its direction on the ground with its strength in meters at the bend height, then its frequency in waves per second, the length of its gusts in meters, the share of its flutter and the bend height in meters, and up to 4 benders, each the center of a sphere in the world with its radius in meters, 0 for none.
layout(binding=1) uniform scene_haylen_wind {
    vec4 wind_direction;
    vec4 wind_settings;
    vec4 wind_benders[4];
};

// The length of the longest strands in meters of the mesh, how far gravity pulls them down, from 0 for stiff bristles, where 1 pulls the tips as hard as the skin holds them up, and how much of the wind of the scene they take.
layout(binding=6) uniform fur3d_shape {
    vec4 fur_shape;
};

void haylen_vertex(inout HaylenVertex v) {
    vec3 n = normalize(v.world_normal);
    vec3 pull = vec3(0.0, -fur_shape.y, 0.0);

    // The gusts roll along the wind over the ground as they do over the foliage, and lean the strands as far as they lean a stem as tall as the bend height.
    float along = dot(v.world_position, wind_direction.xyz) / max(wind_settings.y, 1e-3);
    float gust = sin(6.2831853 * (v.time * wind_settings.x - along)) * 0.5 + 0.5;
    float flutter = sin(v.time * wind_settings.x * 9.0 + dot(v.world_position, vec3(31.0, 17.0, 23.0))) * wind_settings.z;
    float lean = wind_direction.w / max(wind_settings.w, 1e-3) * fur_shape.z;
    pull += wind_direction.xyz * lean * (0.35 + 0.65 * gust + 0.25 * flutter);

    // A bender, such as a hand that strokes the coat, combs the strands inside it away from its center.
    for (int index = 0; index < 4; ++index) {
        vec4 bender = wind_benders[index];
        if (bender.w > 0.0) {
            vec3 away = v.world_position - bender.xyz;
            float distance = length(away);
            pull += away * (2.0 * clamp(1.0 - distance / bender.w, 0.0, 1.0) / max(distance, 1e-4));
        }
    }

    // Only the pull along the skin bends a strand, more toward its tip, and a bent strand keeps its length, so no strand enters the skin or stretches.
    pull = (pull - n * dot(n, pull)) * v.shell;
    v.world_position += normalize(n + pull) * (fur_shape.x * haylen_instance_scale(v.model) * v.shell);
    v.custom0 = vec4(normalize(n + 2.0 * pull), v.shell);
}
@end

@block surface_fragment
// The color of the coat in linear light, then the strands along each texture coordinate, the thickness of a strand at its root as a share of its cell and how much shorter the shortest strand is than the longest, and last how much the light darkens toward the roots, the roughness, how much the strands differ in their shade, and 1 when the texture of the coat holds sRGB values that the sampler does not decode.
layout(binding=7) uniform fur3d_coat {
    vec4 fur_color;
    vec4 fur_strands;
    vec4 fur_look;
};

// The colors of the coat, whose alpha is the length of the strands at each point as a share of the longest, 0 for bare skin.
layout(binding=0) uniform texture2D fur_texture;
layout(binding=0) uniform sampler fur_sampler;

// Four numbers from 0 to 1 that stay with a cell of the grid of the strands.
vec4 fur_noise(vec2 cell) {
    uvec2 value = uvec2(ivec2(cell)) * uvec2(1664525u, 1013904223u) + uvec2(2654435769u, 40503u);
    value.x += value.y * 2246822519u;
    value.y += value.x * 3266489917u;
    value ^= value >> 16u;
    value.x += value.y * 668265263u;
    value.y += value.x * 374761393u;
    value ^= value >> 15u;
    return vec4(vec2(value & 0xFFFFu), vec2(value >> 16u)) / 65535.0;
}

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    vec2 grid = f.uv * fur_strands.xy;
    float pixel = max(max(length(dFdx(grid)), length(dFdy(grid))), 1e-4);
    vec4 texel = texture(sampler2D(fur_texture, fur_sampler), f.uv);
    if (fur_look.w > 0.5) {
        texel.rgb = haylen_decode_srgb(texel.rgb);
    }

    // A strand stands near the middle of its cell, thins toward its tip and ends at its own height.
    float shell = f.custom0.w;
    float coat = clamp(fur_color.a * texel.a * f.color.a, 0.0, 1.0);
    vec4 noise = fur_noise(floor(grid));
    vec2 root = 0.5 + (noise.xy - 0.5) * (1.0 - fur_strands.z);
    float height = coat * (1.0 - fur_strands.w * noise.z);
    float left = clamp(1.0 - shell / max(height, 1e-4), 0.0, 1.0);
    float radius = 0.5 * fur_strands.z * left;

    // The edge of a strand spreads over a pixel, a strand thinner than a pixel covers its share of it, and where the pixels grow past the cells of the strands the shell shows how dense the coat is there on average, so a coat far away turns into a smooth body as long as its strands instead of noise.
    float edge = clamp((radius - distance(fract(grid), root)) / pixel + 0.5, 0.0, 1.0) * clamp(2.0 * radius / pixel, 0.0, 1.0);
    float mean_height = coat * (1.0 - 0.5 * fur_strands.w);
    float body = clamp(2.0 * (1.0 - shell / max(mean_height, 1e-4)), 0.0, 1.0);
    float far = smoothstep(0.35, 1.0, pixel);
    s.alpha = shell > 0.0 ? mix(edge, body, far) : 1.0;

    // The coat holds the light back toward its roots, and each strand has a shade of its own that fades with the strands.
    float depth = clamp(shell / max(mix(height, mean_height, far), 1e-4), 0.0, 1.0);
    float shade = mix(1.0 - fur_look.x * coat, 1.0, depth);
    s.base_color = fur_color.rgb * f.color.rgb * texel.rgb * (shade * (1.0 - fur_look.z * noise.w * (1.0 - far)));
    s.roughness = fur_look.y;
    s.shading = kHaylenShadingHair;
    s.anisotropy_direction = normalize(f.custom0.xyz);
}
@end

// Fur reads the normals and the texture coordinates of its mesh and draws where its mask or the noise of hashed alpha lets it, in the shells of its material: lit by the shading of hair or unlit, with or without vertex colors, on skinned and morphed characters too, in the views with the soft filters of the shadows of their lights, the G-buffer, the mask of outlines and the shadow maps with the moments of the variance filters. Fur in the views of two eyes that a pass of two views draws at once takes every variant of the views, of the G-buffer of their depth prepass, of the mask of their outlines and of the casters of their planar shadows again with `stereo`.
@variants surface3d (shells) (lit) (extensions) (normal) (uv) [color] (mask) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants surface3d (shells) (normal) (uv) [color] (mask) [logdepth] [skin] [morph]
@variants surface3d (shells) (gbuffer) (normal) (uv) [color] (mask) [motion] [logdepth] [skin] [morph]
@variants surface3d (shells) (caster) (normal) (uv) [color] (mask) [depthmoments] [skin] [morph]
@variants surface3d (shells) (outline) (normal) (uv) [color] (mask) [logdepth] [skin] [morph]
@variants surface3d (shells) (stereo) (lit) (extensions) (normal) (uv) [color] (mask) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] [skin] [morph]
@variants surface3d (shells) (stereo) (normal) (uv) [color] (mask) [logdepth] [skin] [morph]
@variants surface3d (shells) (stereo) (gbuffer) (normal) (uv) [color] (mask) [motion] [logdepth] [skin] [morph]
@variants surface3d (shells) (stereo) (caster) (normal) (uv) [color] (mask) [skin] [morph]
@variants surface3d (shells) (stereo) (outline) (normal) (uv) [color] (mask) [logdepth] [skin] [morph]
