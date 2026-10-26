// The forward program of the meshes of 3D, which draws a surface in linear light, times the exposure of its view, into the color image of the view. The renderer compiles it with `HAYLEN_UV` for a base color texture, `HAYLEN_COLOR` for the colors of the vertices, `HAYLEN_MASK` for a surface that draws only where its alpha reaches the cutoff of its material or the threshold of hashed alpha, `HAYLEN_LIT` for a surface that reflects the lights of its view by the metallic and roughness model of glTF, `HAYLEN_NORMAL` for a lit mesh with normals, while a lit mesh without them takes the normal of each face, `HAYLEN_MAPS` for a lit surface with texture coordinates that reads the metallic and roughness, normal, occlusion and emissive textures of its material, `HAYLEN_TANGENT` for such a surface of a mesh with tangents, while one without them takes the directions of its texture coordinates on the screen, `HAYLEN_SHADOWS` for a lit surface of a view whose lights cast shadows, `HAYLEN_OCCLUSION` for a lit surface of a view whose effects write the light of its screen, its occlusion image and its images of reflections and indirect light, `HAYLEN_TRANSMISSION` for a lit surface that lets the light behind it through, which reads a copy of the light of its view, its shadows and the light of its screen, `HAYLEN_LOG_DEPTH` for a view whose camera spreads its depth by the logarithm of the distance, `HAYLEN_GBUFFER` for the thin G-buffer of a view, where an opaque or masked surface writes its normal and roughness instead of its light, and `HAYLEN_MOTION` for a G-buffer that also writes how far each pixel moved since the frame before.
@feature gbuffer HAYLEN_GBUFFER
@feature lit HAYLEN_LIT
@feature normal HAYLEN_NORMAL
@feature tangent HAYLEN_TANGENT
@feature maps HAYLEN_MAPS HAYLEN_UV
@feature uv HAYLEN_UV
@feature color HAYLEN_COLOR
@feature mask HAYLEN_MASK
@feature shadows HAYLEN_SHADOWS
@feature occlusion HAYLEN_OCCLUSION
@feature transmission HAYLEN_TRANSMISSION
@feature motion HAYLEN_MOTION
@feature logdepth HAYLEN_LOG_DEPTH
@include haylen/view3d.glsl
@include haylen/tone3d.glsl
@include haylen/alpha3d.glsl
@vs mesh3d_vs
// The block of the view: the matrix from the world to clip space, the row that gives the depth of a point along the camera, for logarithmic depth the two numbers that turn that depth into the depth of clip space, so the view ends at the near and far planes of its camera, and the matrix from the world to the clip space of the frame before with the row of its depth, and the size of the view in pixels with 1 when its rows run from the bottom, which the motion of the G-buffer reads.
layout(binding=0) uniform mesh3d_view {
    mat4 view_projection;
    vec4 view_depth_row;
    vec4 clip_depth;
    mat4 previous_view_projection;
    vec4 previous_depth_row;
    vec4 view_pixels;
};

// The block of the instance, which the renderer keeps for every instance of a world in a uniform buffer and binds at the place of the instance: its world matrix, the matrix that turns its normals, its tint in linear light and its world matrix in the frame before.
layout(binding=1) uniform mesh3d_instance {
    mat4 model;
    mat4 normal_model;
    vec4 tint;
    mat4 previous_model;
};

in vec3 position;
#ifdef HAYLEN_NORMAL
in vec3 normal;
out vec3 world_normal;
#endif
#ifdef HAYLEN_TANGENT
in vec4 tangent;
out vec4 world_tangent;
#endif
#if defined(HAYLEN_LIT) || defined(HAYLEN_GBUFFER)
out vec3 world_position;
#endif
#ifdef HAYLEN_UV
in vec2 uv0;
out vec2 uv;
#endif
#ifdef HAYLEN_COLOR
in vec4 color;
out vec4 vertex_color;
#endif
out float view_depth;
#ifdef HAYLEN_MOTION
out vec4 previous_clip;
out float previous_distance;
flat out vec4 motion_pixels;
#endif
#ifdef HAYLEN_MASK
out vec3 object_position;
#endif
#ifdef HAYLEN_TRANSMISSION
flat out float model_scale;
#endif
flat out vec4 instance_tint;

void main() {
    vec4 world = model * vec4(position, 1.0);
    gl_Position = view_projection * world;

    // The depth along the camera is affine in the world, so it reaches each fragment exact. With logarithmic depth, the depth of clip space only clips, since the fragment stage writes the depth that the test reads.
    view_depth = dot(view_depth_row, world);
#ifdef HAYLEN_LOG_DEPTH
    gl_Position.z = view_depth * clip_depth.x + clip_depth.y;
#endif
#if defined(HAYLEN_LIT) || defined(HAYLEN_GBUFFER)
    world_position = world.xyz;
#endif
#ifdef HAYLEN_NORMAL
    world_normal = (normal_model * vec4(normal, 0.0)).xyz;
#endif
#ifdef HAYLEN_TANGENT
    // A tangent lies in the surface, so it turns with the surface by the world matrix, and its handedness stays.
    world_tangent = vec4((model * vec4(tangent.xyz, 0.0)).xyz, tangent.w);
#endif
#ifdef HAYLEN_UV
    uv = uv0;
#endif
#ifdef HAYLEN_COLOR
    vertex_color = color;
#endif
#ifdef HAYLEN_MOTION
    vec4 previous_world = previous_model * vec4(position, 1.0);
    previous_clip = previous_view_projection * previous_world;
    previous_distance = dot(previous_depth_row, previous_world);
    motion_pixels = view_pixels;
#endif
#ifdef HAYLEN_MASK
    object_position = position;
#endif
#ifdef HAYLEN_TRANSMISSION
    // The thickness of a transmissive surface follows the scale of its instance, the mean of the lengths of its axes.
    model_scale = (length(model[0].xyz) + length(model[1].xyz) + length(model[2].xyz)) / 3.0;
#endif
    instance_tint = tint;
}
@end

@fs mesh3d_fs
// The base color in linear light, which the renderer decodes from the sRGB of the material, the settings: the alpha cutoff, 1 when the base color texture holds sRGB values that the sampler does not decode, how the surface draws its alpha, 0 with an alpha of 1, 1 premultiplied over what lies behind it, 2 as the share of the samples of each pixel that it covers, 3 against the threshold of hashed alpha and 4 premultiplied and weighed by its distance for weighted transparency, and the turn of the noise of hashed alpha, below 0 for noise that stays on the surface, the surface: the metallic share, the roughness, the scale of the normal texture and the strength of the occlusion texture, and the emission in linear light times its strength, with 1 in its last number when the emissive texture holds sRGB values that the sampler does not decode, the transmission: its share, the index of refraction, the thickness in meters and 1 over the attenuation distance, and the attenuation color in linear light.
layout(binding=2) uniform mesh3d_material {
    vec4 base_color;
    vec4 material_settings;
    vec4 surface;
    vec4 emission;
    vec4 transmission;
    vec4 attenuation;
};

// The lights of the view, at most 128, which match `kMaxViewLights` of the renderer: the position of the camera and the exposure of the view, the count of the lights without a position, which come first, and of those with one, with 1 in its third number for a view of 8 bits, the row of the view matrix that gives the depth of a point along the camera, the logarithmic depth of the view, 1 over its near distance, 1 over the base 2 logarithm of its far distance over its near one, and 1 when depth is reversed, the clusters of the lights with a position, the size of a tile in pixels, the height of the image and 1 when its rows run from the bottom, and their near distance, the scale of their slices and their far distance, 1 in its first number when the effects of the view write the ambient occlusion into the occlusion image, and for each light its position and range, the direction its light travels and its type, its linear color times its intensity, and the cosine of the outer angle of a spot with the scale of its fade, the first tile of its shadows plus 1 and the channel of the occlusion image that holds its contact shadows, or the linear ground color of a hemisphere times its intensity.
layout(binding=3) uniform mesh3d_lights {
    vec4 eye;
    vec4 light_counts;
    vec4 depth_row;
    vec4 log_depth;
    vec4 cluster_tiles;
    vec4 cluster_slices;
    vec4 screen_light;
    vec4 light_positions[128];
    vec4 light_directions[128];
    vec4 light_colors[128];
    vec4 light_extras[128];
};

#ifdef HAYLEN_LIT
// The clusters of the lights with a position: a texel of four bytes for each cluster, the first of its lights in the list in the first three and their count in the fourth, and the list of their places in the lights block, one byte each.
layout(binding=6) uniform texture2D cluster_table;
layout(binding=6) uniform sampler cluster_table_sampler;
layout(binding=7) uniform texture2D cluster_lights;
layout(binding=7) uniform sampler cluster_lights_sampler;

// The linearly transformed cosines of the reflection of GGX that rectangle lights read, across the roughness and down the square root of 1 minus the cosine of the view: the inverse matrix by its entries at the corners, and the share of light that the reflection keeps, the share that Fresnel adds at a grazing view and the middle entry of the matrix.
layout(binding=9) uniform texture2D ltc_matrices;
layout(binding=9) uniform sampler ltc_sampler;
layout(binding=10) uniform texture2D ltc_amplitudes;
layout(binding=10) uniform sampler ltc_amplitudes_sampler;
#endif

#ifdef HAYLEN_UV
layout(binding=0) uniform texture2D base_color_texture;
layout(binding=0) uniform sampler base_color_sampler;
in vec2 uv;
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
#ifdef HAYLEN_SHADOWS
// The shadows of the view, at most 20 tiles of the shadow atlas, which match `kMaxShadowTiles` of the renderer: the direction the camera looks along with the count of the cascades of the sun, the far distance of each cascade, the distance where the shadows of the sun end with the scale of their fade and of the blend between cascades, the size of a texel of the atlas, and for each tile the matrix from the world to its place in the atlas and its depth, the size in meters of one of its texels, at one meter from the light for a perspective tile, with the biases of the light, and the rectangle that keeps its lookups inside it.
layout(binding=4) uniform mesh3d_shadows {
    vec4 shadow_forward;
    vec4 shadow_splits;
    vec4 shadow_fade;
    vec4 shadow_atlas_texel;
    mat4 shadow_matrices[20];
    vec4 shadow_tiles[20];
    vec4 shadow_rects[20];
};

@sample_type shadow_atlas depth
layout(binding=5) uniform texture2D shadow_atlas;
layout(binding=5) uniform samplerShadow shadow_sampler;
#endif
#ifdef HAYLEN_OCCLUSION
// The occlusion image of the view, the share of the light of the sky that reaches each pixel in its red channel and the shares of the direct light of the lights with contact shadows in the others, which the effects of the view wrote at its size.
@sampler_type view_occlusion_sampler nonfiltering
layout(binding=8) uniform texture2D view_occlusion;
layout(binding=8) uniform sampler view_occlusion_sampler;
// The images of the reflections and the indirect light of the view, light without exposure premultiplied by the share in their alpha that it replaces of the light of the sky, which read at each pixel through the sampler of the occlusion image. A view whose effects write neither of them binds an image of one black texel in its place, which every pixel reads.
layout(binding=11) uniform texture2D view_reflections;
layout(binding=12) uniform texture2D view_indirect;
#endif
#ifdef HAYLEN_TRANSMISSION
// The copy of the light of the view that the transmissive surfaces show behind them, the light times the exposure of the view, kept compressed in a view of 8 bits, with smaller mip levels that blur it for rough surfaces, and the turn of the world into the clip space of the view with the size of the view in pixels, 1 when its rows run from the bottom and the count of the mip levels of the copy.
layout(binding=5) uniform mesh3d_transmission {
    mat4 transmission_view_projection;
    vec4 transmission_pixels;
};
layout(binding=13) uniform texture2D view_copy;
layout(binding=11) uniform sampler view_copy_sampler;
flat in float model_scale;
#endif
#ifdef HAYLEN_COLOR
in vec4 vertex_color;
#endif
#ifdef HAYLEN_NORMAL
in vec3 world_normal;
#endif
#ifdef HAYLEN_TANGENT
in vec4 world_tangent;
#endif
#if defined(HAYLEN_LIT) || defined(HAYLEN_GBUFFER)
in vec3 world_position;
#endif
in float view_depth;
#ifdef HAYLEN_MOTION
in vec4 previous_clip;
in float previous_distance;
flat in vec4 motion_pixels;
#endif
#ifdef HAYLEN_MASK
in vec3 object_position;
#endif
flat in vec4 instance_tint;

layout(location=0) out vec4 frag_color;
#ifdef HAYLEN_MOTION
layout(location=1) out vec4 frag_motion;
#endif

@include_block haylen_view3d
@include_block haylen_gamut3d
@include_block haylen_srgb3d
@include_block haylen_alpha3d
@include_block haylen_expand3d

#ifdef HAYLEN_LIT
const float kPi = 3.14159265;

// A perfect mirror would reflect a light of no size as a point of endless brightness, so the highlight keeps the width of a roughness of about 0.045.
const float kMinAlpha = 0.002;

// The share of the change of the normal across a pixel that widens the highlight, and the most it widens it, as squared roughness.
const float kNormalVariance = 0.15;
const float kMaxWidening = 0.2;

// Widens the roughness by how much the normal turns across the pixel, from the creases of a normal texture or the curve of a mesh, so a highlight narrower than a pixel spreads over it instead of sparkling as the surface moves.
float filter_roughness(float roughness, vec3 n) {
    vec3 across = dFdx(n);
    vec3 down = dFdy(n);
    float variance = kNormalVariance * (dot(across, across) + dot(down, down));
    float alpha = roughness * roughness;
    float widened = clamp(alpha * alpha + min(2.0 * variance, kMaxWidening), 0.0, 1.0);
    return sqrt(sqrt(widened));
}

float distribution_ggx(float n_dot_h, float alpha) {
    float alpha2 = alpha * alpha;
    float spread = n_dot_h * n_dot_h * (alpha2 - 1.0) + 1.0;
    return alpha2 / (kPi * spread * spread);
}

// The visibility term of Smith, correlated by height, which holds the denominator of the specular reflection.
float visibility_smith(float n_dot_l, float n_dot_v, float alpha) {
    float alpha2 = alpha * alpha;
    float view_term = n_dot_l * sqrt(n_dot_v * n_dot_v * (1.0 - alpha2) + alpha2);
    float light_term = n_dot_v * sqrt(n_dot_l * n_dot_l * (1.0 - alpha2) + alpha2);
    return 0.5 / (view_term + light_term);
}

vec3 fresnel_schlick(vec3 f0, float v_dot_h) {
    float grazing = 1.0 - v_dot_h;
    float grazing2 = grazing * grazing;
    return f0 + (1.0 - f0) * (grazing2 * grazing2 * grazing);
}

// The share of the light of a sky of one radiance around the surface that the reflection of GGX sends toward the eye, as a scale of the reflectance at normal incidence and a bias, by an analytic fit of the integral over the hemisphere across the roughness and the angle of the view.
vec2 reflect_sky(float n_dot_v, float roughness) {
    vec4 fit = roughness * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
    float bias = min(fit.x * fit.x, exp2(-9.28 * n_dot_v)) * fit.x + fit.y;
    return vec2(-1.04, 1.04) * bias + fit.zw;
}

// The share of the reflection of the sky that the occlusion of a point leaves, narrower than the share of its diffuse light, since a smooth surface reflects the sky from one direction.
float occlude_reflection(float n_dot_v, float roughness, float occlusion) {
    return clamp(pow(max(n_dot_v + occlusion, 0.0), exp2(-16.0 * roughness - 1.0)) - 1.0 + occlusion, 0.0, 1.0);
}

// The light that the surface sends toward the eye for each lux that reaches it along `l`: the diffuse share of Lambert that the Fresnel reflection leaves, and the specular reflection of GGX.
vec3 reflect_light(vec3 n, vec3 v, vec3 l, vec3 diffuse_color, vec3 f0, float alpha) {
    float n_dot_l = dot(n, l);
    if (n_dot_l <= 0.0) {
        return vec3(0.0);
    }

    vec3 h = normalize(l + v);
    float n_dot_v = max(dot(n, v), 0.0001);
    float n_dot_h = max(dot(n, h), 0.0);
    float v_dot_h = max(dot(v, h), 0.0);
    vec3 fresnel = fresnel_schlick(f0, v_dot_h);
    vec3 diffuse = (1.0 - fresnel) * diffuse_color / kPi;
    vec3 specular = fresnel * (distribution_ggx(n_dot_h, alpha) * visibility_smith(n_dot_l, n_dot_v, alpha));
    return (diffuse + specular) * n_dot_l;
}

// A point or spot light fades with the square of its distance, as glTF asks, and to 0 at its range, smoothly enough that no edge shows.
float fade_with_distance(float distance, float range) {
    float ratio = distance / range;
    float ratio2 = ratio * ratio;
    float window = clamp(1.0 - ratio2 * ratio2, 0.0, 1.0);
    return window * window / max(distance * distance, 0.0001);
}

#ifdef HAYLEN_SHADOWS
// The share of a texel that the lookups of the shadows move along the normal of a surface edge on to the light, times the normal bias of the light.
const float kShadowOffset = 0.5;

// The steepest plane that the lookups of the shadows follow, as the tangent of its angle to the light, about 84 degrees, past which a surface takes almost no light and the depth of its plane would run away.
const float kMaxShadowSlope = 10.0;

// Nine lookups of the hardware comparison of depths at the one level of the atlas, which the loops of the lights may run without the slopes of a pixel, each the bilinear blend of four texels, weighted into a tent five texels wide around the point, so the edge of a shadow fades over its texels as a penumbra instead of showing them. Each lookup compares the depth that the plane of the surface has at its own place, from the depth at the point and the slope of the plane, so a surface at any angle to the light never shadows itself inside the tent.
float filter_shadow(vec2 point, float depth, vec2 slope) {
    vec2 size = 1.0 / shadow_atlas_texel.xy;
    vec2 texels = point * size;
    vec2 base = floor(texels + 0.5);
    vec2 share = texels + 0.5 - base;
    base = (base - 0.5) * shadow_atlas_texel.xy;
    vec3 weights_x = vec3(4.0 - 3.0 * share.x, 7.0, 1.0 + 3.0 * share.x);
    vec3 offsets_x = vec3((3.0 - 2.0 * share.x) / weights_x.x - 2.0, (3.0 + share.x) / 7.0, share.x / weights_x.z + 2.0);
    vec3 weights_y = vec3(4.0 - 3.0 * share.y, 7.0, 1.0 + 3.0 * share.y);
    vec3 offsets_y = vec3((3.0 - 2.0 * share.y) / weights_y.x - 2.0, (3.0 + share.y) / 7.0, share.y / weights_y.z + 2.0);
    float lit = 0.0;
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 3; ++x) {
            vec2 place = base + vec2(offsets_x[x], offsets_y[y]) * shadow_atlas_texel.xy;
            float plane = depth + dot(slope, place - point);
            lit += weights_x[x] * weights_y[y] * textureLod(sampler2DShadow(shadow_atlas, shadow_sampler), vec3(place, plane), 0.0);
        }
    }
    return lit / 144.0;
}

// The place of a point of the world in the atlas, with its depth.
vec3 project_shadow(int tile, vec3 point) {
    vec4 clip = shadow_matrices[tile] * vec4(point, 1.0);
    return clip.xyz / clip.w;
}

// The share of the light of one tile that reaches the point, from 0 in shadow to 1 in light. The point moves toward the light by the depth bias of the light, in texels of the tile, and the depth of the plane of its surface around it comes from two points of the plane a texel away, so every lookup of the filter compares the depth of the surface at its own place. A share of a texel along the normal, which grows with the angle between the surface and the light, moves only the place of the lookups, for a curved surface whose plane leaves it inside the filter, and keeps the depth where it is, so the shadow keeps its length.
float sample_shadow(int tile, vec3 p, vec3 surface_normal, vec3 l, float distance) {
    vec4 info = shadow_tiles[tile];
    float texel = info.y > 0.5 ? info.x * distance : info.x;
    float facing = clamp(dot(surface_normal, l), 0.0, 1.0);
    float angle = sqrt(1.0 - facing * facing);
    vec3 receiver = p + l * (info.z * texel);
    vec3 coordinate = project_shadow(tile, receiver);

    vec3 side = abs(surface_normal.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 first = normalize(cross(surface_normal, side)) * texel;
    vec3 second = cross(surface_normal, first);
    vec3 one = project_shadow(tile, receiver + first) - coordinate;
    vec3 two = project_shadow(tile, receiver + second) - coordinate;
    float determinant = one.x * two.y - two.x * one.y;
    vec2 slope = abs(determinant) > 1e-12 ? vec2(one.z * two.y - two.z * one.y, one.x * two.z - two.x * one.z) / determinant : vec2(0.0);
    slope *= min(1.0, kMaxShadowSlope * facing / max(angle, 1e-4));

    // A texel of the tile holds the depth of its middle, which the plane leaves by its slope over half a texel and the blend of four texels by a whole one, so the depth moves toward the light by that much.
    float toward = project_shadow(tile, receiver + l * texel).z - coordinate.z;
    float spread = sign(toward) * dot(abs(slope), shadow_atlas_texel.xy);

    vec2 place = project_shadow(tile, receiver + surface_normal * (info.w * texel * kShadowOffset * angle)).xy;
    vec4 rect = shadow_rects[tile];
    vec2 clamped = clamp(place, rect.xy, rect.zw);
    return filter_shadow(clamped, coordinate.z + spread + dot(slope, clamped - coordinate.xy), slope);
}

// The share of the light of the sun that reaches the point, from the cascade that holds its distance along the camera, blended into the next cascade near its far end and faded to full light near the end of the shadows.
float sample_sun_shadow(int first, vec3 p, vec3 surface_normal, vec3 l) {
    float depth = dot(p - eye.xyz, shadow_forward.xyz);
    int cascades = int(shadow_forward.w + 0.5);
    if (depth >= shadow_fade.x) {
        return 1.0;
    }

    int cascade = cascades - 1;
    for (int index = 0; index < 4; ++index) {
        if (index < cascades && depth < shadow_splits[index]) {
            cascade = index;
            break;
        }
    }

    float lit = sample_shadow(first + cascade, p, surface_normal, l, 1.0);
    float start = cascade == 0 ? 0.0 : shadow_splits[cascade - 1];
    float blend = clamp((depth - shadow_splits[cascade]) * shadow_fade.z / (shadow_splits[cascade] - start) + 1.0, 0.0, 1.0);
    if (blend > 0.0 && cascade + 1 < cascades) {
        lit = mix(lit, sample_shadow(first + cascade + 1, p, surface_normal, l, 1.0), blend);
    }

    float fade = clamp((shadow_fade.x - depth) * shadow_fade.y, 0.0, 1.0);
    return mix(1.0, lit, fade);
}
#endif

// The integral of the clamped cosine over pi across the edge from one corner to the next of a polygon on the sphere of directions, as a vector whose z is the share of the edge, with a fitted form of the angle over its sine, divided by 2 pi, that holds its precision at every angle.
vec3 integrate_edge(vec3 from, vec3 to) {
    float x = dot(from, to);
    float y = abs(x);
    float a = 0.8543985 + (0.4965155 + 0.0145206 * y) * y;
    float b = 3.4175940 + (4.1616724 + y) * y;
    float v = a / b;
    float angle_over_sine = x > 0.0 ? v : 0.5 * inversesqrt(max(1.0 - x * x, 1e-7)) - v;
    return cross(from, to) * angle_over_sine;
}

// The share of a rectangle of four corners, around a point in the frame of a normal and a view, that the clamped cosine turned by the inverse matrix gathers, past the part of the rectangle below the horizon of the surface, which its corners cut away. The corners run clockwise seen from the point, so the lit side gathers a negative sum.
float integrate_rectangle(mat3 to_local, vec3 p, vec3 corners[4]) {
    vec3 local[4];
    for (int index = 0; index < 4; ++index) {
        local[index] = to_local * (corners[index] - p);
    }

    // Each edge keeps the part above the horizon: a corner above it, and the point where an edge crosses it.
    vec3 clipped[5];
    int count = 0;
    for (int index = 0; index < 4; ++index) {
        vec3 from = local[index];
        vec3 to = local[index < 3 ? index + 1 : 0];
        if (from.z > 0.0) {
            clipped[count] = from;
            count += 1;
        }
        if ((from.z > 0.0) != (to.z > 0.0)) {
            clipped[count] = mix(from, to, from.z / (from.z - to.z));
            count += 1;
        }
    }

    if (count < 3) {
        return 0.0;
    }

    vec3 sum = vec3(0.0);
    vec3 first = normalize(clipped[0]);
    vec3 previous = first;
    for (int index = 1; index < 5; ++index) {
        if (index >= count) {
            break;
        }
        vec3 next = normalize(clipped[index]);
        sum += integrate_edge(previous, next);
        previous = next;
    }
    sum += integrate_edge(previous, first);
    return max(-sum.z, 0.0);
}

// The light of a rectangle light, whose luminance reaches the point from every point of its lit side: the reflection of GGX through the linearly transformed cosine of the roughness and the angle of the view, scaled by the share it keeps with the Fresnel reflection, and the diffuse light of a plain cosine.
vec3 light_rectangle(int index, vec3 n, vec3 v, vec3 p, vec3 diffuse_color, vec3 f0, float alpha) {
    vec4 place = light_positions[index];
    vec3 facing = light_directions[index].xyz;
    vec4 extra = light_extras[index];
    vec3 across = extra.xyz;
    vec3 up = normalize(cross(facing, across)) * extra.w;
    vec3 center = place.xyz;
    vec3 corners[4] = vec3[4](center - across - up, center + across - up, center + across + up, center - across + up);

    vec3 tangent = v - n * dot(v, n);
    tangent = dot(tangent, tangent) > 1e-8 ? normalize(tangent) : normalize(cross(n, abs(n.x) < 0.9 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0)));
    mat3 frame = transpose(mat3(tangent, cross(n, tangent), n));

    // The table runs from 0 to 1 across the roughness and down the square root of 1 minus the cosine of the view, through the middles of its 64 cells, and has one level, which the loops of the lights read without the slopes of a pixel.
    vec2 cell = vec2(sqrt(alpha), sqrt(1.0 - clamp(dot(n, v), 0.0, 1.0))) * (63.0 / 64.0) + 0.5 / 64.0;
    vec4 matrix = textureLod(sampler2D(ltc_matrices, ltc_sampler), cell, 0.0);
    vec4 amplitude = textureLod(sampler2D(ltc_amplitudes, ltc_amplitudes_sampler), cell, 0.0);
    // The table keeps the inverse by its rows: its first row and first column, first row and last column, last row and first column and last row and last column, and its middle entry with the amplitudes.
    mat3 inverse = mat3(vec3(matrix.x, 0.0, matrix.z), vec3(0.0, amplitude.z, 0.0), vec3(matrix.y, 0.0, matrix.w));
    float specular = integrate_rectangle(inverse * frame, p, corners);
    float diffuse = integrate_rectangle(frame, p, corners);
    vec3 reflected = f0 * amplitude.x + (1.0 - f0) * amplitude.y;

    float distance = length(center - p);
    float ratio = distance / place.w;
    float ratio2 = ratio * ratio;
    float window = clamp(1.0 - ratio2 * ratio2, 0.0, 1.0);
    return (reflected * specular + diffuse_color * diffuse) * (light_colors[index].rgb * window * window);
}

#ifdef HAYLEN_OCCLUSION
// The occlusion image of the light of the screen at the pixel, which the lit surface reads once.
vec4 screen_shares = vec4(1.0);

// The share of the direct light of a directional, point or spot light that its contact shadows leave, from the channel of the occlusion image that its fourth extra names, or all of it for a light without them.
float contact_share(int index) {
    int channel = int(light_extras[index].w + 0.5);
    return channel == 1 ? screen_shares.g : (channel == 2 ? screen_shares.b : (channel == 3 ? screen_shares.a : 1.0));
}
#endif

// The direct light of a point or spot light, which fades with its distance and, for a spot, toward the edge of its cone, and which the shadows of a light that casts them and its contact shadows hold back.
vec3 light_point(int index, vec3 n, vec3 v, vec3 p, vec3 surface_normal, vec3 diffuse_color, vec3 f0, float alpha) {
    vec4 place = light_positions[index];
    vec3 to_light = place.xyz - p;
    float distance = length(to_light);
    vec3 l = to_light / max(distance, 0.0001);
    float fade = fade_with_distance(distance, place.w);
    vec4 extra = light_extras[index];
    int type = int(light_directions[index].w + 0.5);
    if (type == 2) {
        float along = clamp((dot(-l, light_directions[index].xyz) - extra.x) * extra.y, 0.0, 1.0);
        fade *= along * along;
    }
#ifdef HAYLEN_OCCLUSION
    fade *= contact_share(index);
#endif
#ifdef HAYLEN_SHADOWS
    int shadow = int(extra.z + 0.5) - 1;
    if (shadow >= 0 && fade > 0.0) {
        // A point light keeps the six faces of its cube in turn, and the point looks in the face of the axis along which it lies farthest from the light.
        if (type == 1) {
            vec3 away = abs(to_light);
            int face = away.x >= away.y && away.x >= away.z ? (to_light.x < 0.0 ? 0 : 1) : (away.y >= away.z ? (to_light.y < 0.0 ? 2 : 3) : (to_light.z < 0.0 ? 4 : 5));
            shadow += face;
        }
        fade *= sample_shadow(shadow, p, surface_normal, l, distance);
    }
#endif
    return reflect_light(n, v, l, diffuse_color, f0, alpha) * (light_colors[index].rgb * fade);
}

// The cluster of the pixel at the depth, by its tile across the image, counted from the top, and its slice of depth, or -1 past the far distance of the clusters, where no light with a position reaches.
int find_cluster(float depth) {
    if (depth >= cluster_slices.z) {
        return -1;
    }

    vec2 pixel = gl_FragCoord.xy;
    float from_top = cluster_tiles.w > 0.5 ? cluster_tiles.z - pixel.y : pixel.y;
    int column = min(int(pixel.x / cluster_tiles.x), 15);
    int row = min(int(from_top / cluster_tiles.y), 8);
    int slice = depth <= cluster_slices.x ? 0 : clamp(int(floor(log(depth / cluster_slices.x) * cluster_slices.y)), 0, 23);
    return (slice * 9 + row) * 16 + column;
}

// The light of the surface: the direct light of each light without a position and of each light of the cluster of the pixel, which the shadows of a light that casts them hold back, and the light of the ambient and hemisphere lights, which act as a sky of their colors around the surface, whose diffuse light the occlusion darkens, since it comes from every side, and whose reflection it darkens by the narrower share that a surface reflects the sky from. A hemisphere light reflects the color of the side of its sky that the reflection of the view points to, turned toward the normal as the roughness spreads the reflection.
vec3 light_surface(vec3 n, vec3 v, vec3 p, vec3 surface_normal, vec3 base, float metallic, float roughness, float occlusion) {
    // A dielectric reflects at a head-on view the share that its index of refraction gives, 0.04 for the default of 1.5, and the light that passes through a transmissive surface takes the place of the light it scatters.
    vec3 diffuse_color = base * (1.0 - metallic) * (1.0 - transmission.x);
    float reflectance = (transmission.y - 1.0) / (transmission.y + 1.0);
    vec3 f0 = mix(vec3(reflectance * reflectance), base, metallic);
    float alpha = max(roughness * roughness, kMinAlpha);
    float n_dot_v = max(dot(n, v), 0.0001);
    vec3 reflected = normalize(mix(reflect(-v, n), n, alpha));
    vec3 direct = vec3(0.0);
    vec3 ambient = vec3(0.0);
    vec3 sky = vec3(0.0);
    int count = int(light_counts.x + 0.5);
#ifdef HAYLEN_OCCLUSION
    screen_shares = texelFetch(sampler2D(view_occlusion, view_occlusion_sampler), ivec2(gl_FragCoord.xy), 0);
#endif

    for (int index = 0; index < 128; ++index) {
        if (index >= count) {
            break;
        }

        vec4 direction = light_directions[index];
        vec3 color = light_colors[index].rgb;
        int type = int(direction.w + 0.5);
        if (type == 0) {
            float lit = 1.0;
#ifdef HAYLEN_SHADOWS
            int shadow = int(light_extras[index].z + 0.5) - 1;
            if (shadow >= 0) {
                lit = sample_sun_shadow(shadow, p, surface_normal, -direction.xyz);
            }
#endif
#ifdef HAYLEN_OCCLUSION
            lit *= contact_share(index);
#endif
            direct += reflect_light(n, v, -direction.xyz, diffuse_color, f0, alpha) * (color * lit);
        } else if (type == 3) {
            ambient += color;
            sky += color;
        } else {
            vec3 ground = light_extras[index].rgb;
            ambient += mix(ground, color, 0.5 - 0.5 * dot(n, direction.xyz));
            sky += mix(ground, color, 0.5 - 0.5 * dot(reflected, direction.xyz));
        }
    }

    int cluster = find_cluster(dot(depth_row, vec4(p, 1.0)));
    if (cluster >= 0) {
        uint cell = uint(cluster);
        vec4 entry = texelFetch(sampler2D(cluster_table, cluster_table_sampler), ivec2(int(cell % 64u), int(cell / 64u)), 0) * 255.0 + 0.5;
        int first = int(entry.r) + int(entry.g) * 256 + int(entry.b) * 65536;
        int lights = int(entry.a);
        for (int index = 0; index < 128; ++index) {
            if (index >= lights) {
                break;
            }

            uint place = uint(first + index);
            int light = int(texelFetch(sampler2D(cluster_lights, cluster_lights_sampler), ivec2(int(place % 256u), int(place / 256u)), 0).r * 255.0 + 0.5);
            if (int(light_directions[light].w + 0.5) == 5) {
                direct += light_rectangle(light, n, v, p, diffuse_color, f0, alpha);
            } else {
                direct += light_point(light, n, v, p, surface_normal, diffuse_color, f0, alpha);
            }
        }
    }

#ifdef HAYLEN_OCCLUSION
    occlusion *= mix(1.0, screen_shares.r, screen_light.x);
#endif
    // A sky that gives a surface facing it the illuminance E has the radiance E / pi in every direction.
    vec3 diffuse_light = ambient * occlusion;
    vec3 mirrored = sky / kPi * occlude_reflection(n_dot_v, roughness, occlusion);
#ifdef HAYLEN_OCCLUSION
    // The indirect light of the screen adds the light it found and keeps the light of the sky for the share of its rays that found nothing, and the reflections of the screen replace the reflection of the sky by the share they found. An image of one texel gives its texel to every pixel.
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    ivec2 bounce_last = textureSize(sampler2D(view_indirect, view_occlusion_sampler), 0) - 1;
    ivec2 found_last = textureSize(sampler2D(view_reflections, view_occlusion_sampler), 0) - 1;
    vec4 bounced = texelFetch(sampler2D(view_indirect, view_occlusion_sampler), min(pixel, bounce_last), 0);
    vec4 found = texelFetch(sampler2D(view_reflections, view_occlusion_sampler), min(pixel, found_last), 0);
    diffuse_light = diffuse_light * (1.0 - bounced.a) + bounced.rgb;
    mirrored = mirrored * (1.0 - found.a) + found.rgb;
#endif
    vec2 sky_share = reflect_sky(n_dot_v, roughness);
    return direct + diffuse_color / kPi * diffuse_light + mirrored * (f0 * sky_share.x + sky_share.y);
}
#endif

#ifdef HAYLEN_TRANSMISSION
// The light behind a transmissive surface that passes through it: the ray of the view bends into the surface by the index of refraction and leaves the volume behind it after its thickness, where the copy of the light of the view shows what lies there, blurred by the roughness as the index of refraction spreads it, tinted by the base color, by the attenuation color over the distance the light crossed, and by the share that the surface does not reflect.
vec3 transmit_light(vec3 n, vec3 v, vec3 p, vec3 base, float metallic, float roughness) {
    vec3 ray = refract(-v, n, 1.0 / transmission.y) * (transmission.z * model_scale);
    vec4 clip = transmission_view_projection * vec4(p + ray, 1.0);
    vec2 device = clip.xy / max(clip.w, 1e-6);
    if (transmission_pixels.z < 0.5) {
        device.y = -device.y;
    }
    float spread = roughness * clamp(transmission.y * 2.0 - 2.0, 0.0, 1.0);
    float level = log2(max(transmission_pixels.x, transmission_pixels.y)) * spread;
    vec3 behind = textureLod(sampler2D(view_copy, view_copy_sampler), device * 0.5 + 0.5, min(level, transmission_pixels.w - 1.0)).rgb;
    if (light_counts.z > 0.5) {
        behind = haylen_expand_light(behind);
    }
    vec3 crossed = transmission.w > 0.0 ? pow(attenuation.rgb, vec3(length(ray) * transmission.w)) : vec3(1.0);
    float reflectance = (transmission.y - 1.0) / (transmission.y + 1.0);
    float f0 = reflectance * reflectance;
    float fresnel = f0 + (1.0 - f0) * pow(1.0 - clamp(dot(n, v), 0.0, 1.0), 5.0);
    return behind / eye.w * base * crossed * (transmission.x * (1.0 - metallic) * (1.0 - fresnel));
}
#endif

#ifdef HAYLEN_MAPS
// Takes the normal of the normal texture from the space of the tangents of the surface into the world, where its x runs along the first texture coordinate and its y against the second, up the image as glTF lays it out: along the tangents of the mesh, or along the directions of the texture coordinates on the screen, whose frame takes the sign of the side of the screen that each graphics API counts its rows from.
vec3 map_normal(vec3 n, vec3 p, vec3 texel) {
    vec3 tangent_normal = vec3((texel.xy * 2.0 - 1.0) * surface.z, texel.z * 2.0 - 1.0);
#ifdef HAYLEN_TANGENT
    vec3 t = normalize(world_tangent.xyz - n * dot(n, world_tangent.xyz));
    vec3 b = cross(n, t) * world_tangent.w;
#else
    vec3 dp1 = dFdx(p);
    vec3 dp2 = dFdy(p);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);
    vec3 dp2_across = cross(dp2, n);
    vec3 dp1_across = cross(n, dp1);
    float side = dot(n, cross(dp1, dp2)) < 0.0 ? -1.0 : 1.0;
    vec3 t = (dp2_across * duv1.x + dp1_across * duv2.x) * side;
    vec3 b = -(dp2_across * duv1.y + dp1_across * duv2.y) * side;
    float length_inverse = inversesqrt(max(max(dot(t, t), dot(b, b)), 1e-20));
    t *= length_inverse;
    b *= length_inverse;
#endif
    return normalize(t * tangent_normal.x + b * tangent_normal.y + n * tangent_normal.z);
}
#endif

void main() {
#ifdef HAYLEN_LOG_DEPTH
    gl_FragDepth = haylen_log_depth(view_depth, log_depth);
#endif
    vec4 result = base_color * instance_tint;
#ifdef HAYLEN_UV
    vec4 texel = texture(sampler2D(base_color_texture, base_color_sampler), uv);
    if (material_settings.y > 0.5) {
        texel.rgb = haylen_decode_srgb(texel.rgb);
    }
    result *= texel;
#endif
#ifdef HAYLEN_COLOR
    result *= vertex_color;
#endif
#ifdef HAYLEN_MASK
    // A hashed surface draws where its alpha reaches the noise of the point, and a masked one with several samples in each pixel turns its alpha into the share of the samples it covers, sharpened to a step one pixel wide at the cutoff, so the cut edge smooths without blurring the inside. With one sample, a masked surface draws only where its alpha reaches the cutoff.
    if (material_settings.z > 2.5) {
        if (result.a < haylen_hashed_alpha_threshold(object_position, gl_FragCoord.xy, material_settings.w)) {
            discard;
        }
    } else if (material_settings.z > 1.5) {
        result.a = clamp((result.a - material_settings.x) / max(fwidth(result.a), 1e-4) + 0.5, 0.0, 1.0);
    } else if (result.a < material_settings.x) {
        discard;
    }
#endif
#if defined(HAYLEN_LIT) || defined(HAYLEN_GBUFFER)
    vec3 v = normalize(eye.xyz - world_position);
#ifdef HAYLEN_NORMAL
    // The back face of a surface drawn from both sides faces the other way.
    vec3 n = normalize(world_normal);
    if (!gl_FrontFacing) {
        n = -n;
    }
#else
    // A mesh without normals takes the normal of each face, turned toward the eye, since the eye sees the side of a face that it draws.
    vec3 n = normalize(cross(dFdx(world_position), dFdy(world_position)));
    if (dot(n, v) < 0.0) {
        n = -n;
    }
#endif
#endif
#ifdef HAYLEN_GBUFFER
    // The G-buffer keeps the normal of the surface without its normal texture, and the roughness of its material.
    frag_color = vec4(haylen_fold_normal(n), surface.y, 1.0);
#ifdef HAYLEN_MOTION
    // The pixel where the point of the surface lay in the frame before, through the matrices of the instance and of the view in that frame, and its distance along the camera then.
    vec2 device = previous_clip.xy / previous_clip.w;
    if (motion_pixels.z < 0.5) {
        device.y = -device.y;
    }
    vec2 previous_pixel = (device * 0.5 + 0.5) * motion_pixels.xy;
    frag_motion = vec4(gl_FragCoord.xy - previous_pixel, previous_distance, 1.0);
#endif
#else
#ifdef HAYLEN_LIT
    vec3 surface_normal = n;
    float metallic = surface.x;
    float roughness = surface.y;
    float occlusion = 1.0;
    vec3 emitted = emission.rgb;
#ifdef HAYLEN_MAPS
    vec4 metallic_roughness = texture(sampler2D(metallic_roughness_texture, metallic_roughness_sampler), uv);
    metallic *= metallic_roughness.b;
    roughness *= metallic_roughness.g;
    n = map_normal(n, world_position, texture(sampler2D(normal_texture, normal_sampler), uv).rgb);
    occlusion = 1.0 + surface.w * (texture(sampler2D(occlusion_texture, occlusion_sampler), uv).r - 1.0);
    vec3 glow = texture(sampler2D(emissive_texture, emissive_sampler), uv).rgb;
    if (emission.w > 0.5) {
        glow = haylen_decode_srgb(glow);
    }
    emitted *= glow;
#endif
    roughness = filter_roughness(roughness, n);
    vec3 base = result.rgb;
    result.rgb = light_surface(n, v, world_position, surface_normal, base, metallic, roughness, occlusion) + emitted;
#ifdef HAYLEN_TRANSMISSION
    result.rgb += transmit_light(n, v, world_position, base, metallic, roughness);
#endif
#endif
    // Opaque surfaces and the points that a hashed surface draws hide what lies behind them.
    if (material_settings.z < 0.5 || (material_settings.z > 2.5 && material_settings.z < 3.5)) {
        result.a = 1.0;
    }
    // A view whose format holds no light below 0 brings a color outside sRGB, such as one of a texture of Display P3, into its gamut with its hue kept, and a view of 8 bits keeps its light compressed as x / (1 + x), which its output expands, so light above white survives the bytes of its image.
    vec3 shown = result.rgb * eye.w;
    if (light_counts.w > 0.5) {
        shown = haylen_fit_gamut(shown, vec3(0.2126, 0.7152, 0.0722));
    }
    if (light_counts.z > 0.5) {
        shown = shown / (1.0 + shown);
    }

    // Blended surfaces draw premultiplied by their alpha, the samples that a masked surface covers take its color as it is, and opaque surfaces keep an alpha of 1.
    frag_color = material_settings.z > 1.5 && material_settings.z < 2.5 ? vec4(shown, result.a) : vec4(shown * result.a, result.a);

    // A surface of weighted transparency weighs its light and its alpha by its distance in meters, so near surfaces count more than far ones where several cover a pixel, within bounds that keep the sums of half floats from overflowing.
    if (material_settings.z > 3.5) {
        float distance = max(view_depth, 0.0);
        frag_color *= clamp(1.0 / (1e-5 + pow(distance / 5.0, 2.0) + pow(distance / 200.0, 6.0)), 1e-3, 300.0);
    }
#endif
}
@end

@program mesh3d mesh3d_vs mesh3d_fs

// Unlit surfaces take a texture, vertex colors and a mask, and lit ones also their normals, the textures of their materials, shadows and the light of the screen. Transmissive surfaces read the shadows, the light of the screen and every texture of their material whatever they hold, so they pick only their normals, tangents, textures and vertex colors, and the G-buffer takes the normals, the alpha of a mask and the motion. Each compiles with and without logarithmic depth.
@variants mesh3d [uv] [color] [mask] [logdepth]
@variants mesh3d (lit) [uv|maps|normal|normal uv|normal maps|normal tangent maps] [color] [mask] [shadows] [occlusion] [logdepth]
@variants mesh3d (lit) [maps|normal|normal maps|normal tangent maps] [color] (shadows) (occlusion) (transmission) [logdepth]
@variants mesh3d (gbuffer) [normal] [mask|uv mask|color mask|uv color mask] [motion] [logdepth]
