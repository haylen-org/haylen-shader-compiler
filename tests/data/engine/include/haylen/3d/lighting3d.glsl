// The light of the surfaces of 3D, which `haylen/3d/surface3d.glsl` pastes into the fragment stage of every surface shader with `@include_block haylen_lighting3d`: the lights block of a view with its clusters, the shadows of its lights, the light of its screen and the copy of its light behind transmissive surfaces, and the metallic and roughness model of glTF that reflects them. It reads the header of the lights and the depth image of the view that `haylen_view_lights3d` of `haylen/3d/draw3d.glsl` declares, which the stage pastes before it. A surface shader reaches it through its hook alone, which fills a `HaylenSurface`.
@include haylen/3d/brdf3d.glsl
@block haylen_lighting3d
@include_block haylen_brdf3d
// A lit surface with extensions reads the layers over its model, while the simple models of `HAYLEN_SIMPLE` leave them out.
#if defined(HAYLEN_LIT) && defined(HAYLEN_EXTENSIONS) && !defined(HAYLEN_SIMPLE)
#define HAYLEN_LAYERS
#endif
#ifdef HAYLEN_LIT
// The lights of the view, at most 2048, which match `RenderSettings3D::kMaxLights`, the most that the light budget of the renderer takes, four vectors each: its position and range, the direction its light travels and its type, its linear color times its intensity with the intensity of its shadows, and the cosine of the outer angle of a spot with the scale of its fade, the first tile of its shadows plus 1 and the channel of the occlusion image that holds its contact shadows, or the linear ground color of a hemisphere times its intensity, or for a point light with a profile the place of its profile plus 1 and its packed width axis before its shadows. The profiles of the point lights, at most 8, which match `RenderWorld3D::kMaxLightProfiles`, lie before the records of the lights, 256 vectors each: the shares of the peak intensity of a light along 64 vertical angles from its direction to its back, each a row of 16 horizontal angles around a whole turn from its width axis, four to a vector. The decals of the view, at most 256, which match `RenderWorld3D::kMaxViewDecals`, follow the records of its lights, eight vectors each, which `haylen_apply_decal` describes. The clusters of the lights with a position and of the decals lie in words of 32 bits: two for each cluster, the first of its entries in the list and their count, and after them the list, the place of each light in 16 bits, two to a word, with each decal past the lights in the order that the decals lie over each other. The linearly transformed cosines of the reflection of GGX that rectangle lights read lie in two layers of 64 by 64 cells across the roughness and down the square root of 1 minus the cosine of the view: the inverse matrix by its entries at the corners in the first layer, and the share of light that the reflection keeps, the share that Fresnel adds at a grazing view and the middle entry of the matrix in the second. A device with storage buffers reads the three from storage buffers, and the others read them from one data image of floats 1024 texels wide, so the lights of a surface take one texture unit: the cells in its first 8 rows, which match `kLtcRows` of the renderer, the vectors of the profiles one to a texel in the next 2 rows, which match `kProfileRows`, the vectors of the lights and of the decals one to a texel in the next 10 rows, which match `kLightRows`, and the words under them, two to a texel as their lower and upper halves of 16 bits.
#ifdef HAYLEN_STORAGE_BUFFERS
layout(binding=0) readonly buffer haylen_light_records {
    vec4 haylen_lights[];
};
layout(binding=1) readonly buffer haylen_cluster_words {
    uint haylen_clusters[];
};
layout(binding=3) readonly buffer haylen_ltc_cells {
    vec4 haylen_ltc[];
};

vec4 haylen_profile_vector(int vector) {
    return haylen_lights[vector];
}

vec4 haylen_light(int index, int part) {
    return haylen_lights[2048 + index * 4 + part];
}

uint haylen_cluster_word(int word) {
    return haylen_clusters[word];
}

vec4 haylen_ltc_cell(int cell) {
    return haylen_ltc[cell];
}
#else
@sample_type haylen_light_data unfilterable_float
layout(binding=6) uniform texture2D haylen_light_data;
@sampler_type haylen_light_sampler nonfiltering
layout(binding=6) uniform sampler haylen_light_sampler;

vec4 haylen_profile_vector(int vector) {
    return texelFetch(sampler2D(haylen_light_data, haylen_light_sampler), ivec2(vector % 1024, 8 + vector / 1024), 0);
}

vec4 haylen_light(int index, int part) {
    int texel = index * 4 + part;
    return texelFetch(sampler2D(haylen_light_data, haylen_light_sampler), ivec2(texel % 1024, 10 + texel / 1024), 0);
}

uint haylen_cluster_word(int word) {
    int texel = word / 2;
    vec4 halves = texelFetch(sampler2D(haylen_light_data, haylen_light_sampler), ivec2(texel % 1024, 20 + texel / 1024), 0);
    vec2 pair = (word % 2) == 0 ? halves.xy : halves.zw;
    return uint(pair.x + 0.5) | (uint(pair.y + 0.5) << 16u);
}

vec4 haylen_ltc_cell(int cell) {
    return texelFetch(sampler2D(haylen_light_data, haylen_light_sampler), ivec2(cell % 1024, cell / 1024), 0);
}
#endif

vec4 haylen_light_position(int index) {
    return haylen_light(index, 0);
}

vec4 haylen_light_direction(int index) {
    return haylen_light(index, 1);
}

vec4 haylen_light_color(int index) {
    return haylen_light(index, 2);
}

vec4 haylen_light_extra(int index) {
    return haylen_light(index, 3);
}

// The share of the peak intensity of one sample of a profile, at a row of its vertical angles and a column of its horizontal angles.
float haylen_profile_sample(int profile, int row, int column) {
    int place = row * 16 + column;
    vec4 four = haylen_profile_vector(profile * 256 + place / 4);
    return dot(four, vec4(equal(ivec4(place % 4), ivec4(0, 1, 2, 3))));
}

// The width axis of a light with a profile, which its record packs into one number as two whole numbers of 12 bits of the octahedral encoding of the axis.
vec3 haylen_profile_width(float packed_width) {
    float high = floor(packed_width / 4096.0);
    vec2 place = vec2(high, packed_width - high * 4096.0) * (2.0 / 4095.0) - 1.0;
    vec3 axis = vec3(place, 1.0 - abs(place.x) - abs(place.y));
    float fold = max(-axis.z, 0.0);
    axis.xy += vec2(axis.x >= 0.0 ? -fold : fold, axis.y >= 0.0 ? -fold : fold);
    return normalize(axis);
}

// The share of the peak intensity that a point light with a profile sends along a direction away from it, by the vertical angle from its direction and the horizontal angle around its direction from its width axis toward the cross product of its direction and its width axis, blended between the four nearest samples as `LightProfile3D::sample` blends them.
float haylen_light_profile(int profile, vec3 away, vec3 axis, float packed_width) {
    vec3 width = haylen_profile_width(packed_width);
    vec3 side = cross(axis, width);
    float row = acos(clamp(dot(away, axis), -1.0, 1.0)) * (63.0 / 3.14159265);
    float column = fract(atan(dot(away, side), dot(away, width)) * (1.0 / 6.28318531)) * 16.0;
    int top = min(int(row), 62);
    int left = min(int(column), 15);
    int right = (left + 1) % 16;
    float upper = mix(haylen_profile_sample(profile, top, left), haylen_profile_sample(profile, top, right), column - float(left));
    float lower = mix(haylen_profile_sample(profile, top + 1, left), haylen_profile_sample(profile, top + 1, right), column - float(left));
    return mix(upper, lower, row - float(top));
}

// A layer of the table of the linearly transformed cosines between its cells, blended from the four nearest, at a place that runs from 0 to 63 along both sides of the table.
vec4 haylen_ltc_lookup(int layer, vec2 place) {
    vec2 corner = min(floor(place), vec2(62.0));
    vec2 share = place - corner;
    int first = layer * 4096 + int(corner.y) * 64 + int(corner.x);
    vec4 top = mix(haylen_ltc_cell(first), haylen_ltc_cell(first + 1), share.x);
    vec4 bottom = mix(haylen_ltc_cell(first + 64), haylen_ltc_cell(first + 65), share.x);
    return mix(top, bottom, share.y);
}
#endif
#if defined(HAYLEN_LIT) || defined(HAYLEN_DISPLAY)
// The sampler that blends the four nearest texels and the two nearest mip levels, which the moments of the shadows and the reflection cube of the environment read through, since the vertex stage of a skinned or morphed mesh takes the slot of another sampler.
layout(binding=9) uniform sampler haylen_linear_sampler;

// The reflection cube of the environment of the view: the light of its sky filtered by the reflection of GGX at a roughness that runs from 0 at its first mip level to 1 at its last, whose count of levels less 1 the second number of `haylen_environment` holds. A view without an environment binds a cube of one black texel and gives a reflection intensity of 0.
layout(binding=16) uniform textureCube haylen_environment_cube;

// The light of the sky of the environment that a direction looks along at a roughness, times the reflection intensity of the environment. The cube holds the sky without its rotation, so the direction turns back by the quaternion of `haylen_environment_turn`, the inverse of the rotation of the sky.
vec3 haylen_environment_light(vec3 direction, float roughness) {
    vec4 turn = haylen_environment_turn;
    vec3 sky_direction = direction + 2.0 * cross(turn.xyz, cross(turn.xyz, direction) + turn.w * direction);
    vec3 light = textureLod(samplerCube(haylen_environment_cube, haylen_linear_sampler), sky_direction, roughness * haylen_environment.y).rgb;
    return light * haylen_environment.x;
}

// The illuminance that the ambient light of the environment gives a surface that faces a direction, from the nine spherical harmonics of the irradiance of the view, which hold zeros without an environment.
vec3 haylen_environment_irradiance(vec3 n) {
    vec3 light = haylen_irradiance[0].rgb * 0.282095;
    light += haylen_irradiance[1].rgb * (0.488603 * n.y) + haylen_irradiance[2].rgb * (0.488603 * n.z) + haylen_irradiance[3].rgb * (0.488603 * n.x);
    light += haylen_irradiance[4].rgb * (1.092548 * n.x * n.y) + haylen_irradiance[5].rgb * (1.092548 * n.y * n.z) + haylen_irradiance[6].rgb * (0.315392 * (3.0 * n.z * n.z - 1.0));
    light += haylen_irradiance[7].rgb * (1.092548 * n.x * n.z) + haylen_irradiance[8].rgb * (0.546274 * (n.x * n.x - n.y * n.y));
    return max(light, vec3(0.0));
}
#endif
#ifdef HAYLEN_SHADOWS
// The shadows of the view, at most 132 tiles of the shadow atlas, four cascades of the sun and 128 tiles of spot and point lights, which match `kMaxTiles` of the shadow planner of the renderer: the direction the camera looks along with the count of the cascades of the sun, the far distance of each cascade, the distance where the shadows of the sun end with the scale of their fade and of the blend between cascades, the size of a texel of the atlas with 1 when depth is reversed, and for each tile the matrix from the world to its place in the atlas and its depth, the size in meters of one of its texels, at one meter from the light for a perspective tile, with the biases of the light, the rectangle that keeps its lookups inside it, and its filter: 0 for the percentage-closer filter or 1 for the percentage-closer soft shadows, each with the size of the source of the light, or 2 or 3 for the variance or exponential variance filter with 1 over the range of a spot or point light, or 0 for a cascade, and the two numbers that turn a depth of the tile into a distance from the light.
layout(binding=4) uniform haylen_surface_shadows {
    vec4 haylen_shadow_forward;
    vec4 haylen_shadow_splits;
    vec4 haylen_shadow_fade;
    vec4 haylen_shadow_atlas_texel;
    mat4 haylen_shadow_matrices[132];
    vec4 haylen_shadow_tiles[132];
    vec4 haylen_shadow_rects[132];
    vec4 haylen_shadow_filters[132];
};

@sample_type haylen_shadow_atlas depth
layout(binding=5) uniform texture2D haylen_shadow_atlas;
layout(binding=5) uniform samplerShadow haylen_shadow_sampler;
#endif
#if defined(HAYLEN_OCCLUSION) || defined(HAYLEN_SHADOWS)
// The sampler that reads single texels, of the images of the light of the screen and of the depths of the shadow atlas.
@sampler_type haylen_nearest_sampler nonfiltering
layout(binding=8) uniform sampler haylen_nearest_sampler;
#endif
#ifdef HAYLEN_SHADOWS
// The shadow atlas again, whose depths the search for the casters in front of a point reads one by one.
@sample_type haylen_shadow_depths depth
layout(binding=15) uniform texture2D haylen_shadow_depths;

// Two layers of half floats over the atlas at half its size with the same texture coordinates. The first is the transmittance map of the shadows, which the tiles whose casters include transparent surfaces fill: the share of each color of the light that those casters let through, the product of every one that a texel sees, and the depth of the nearest of them in its alpha. The second holds the moments of the depths of the tiles of the variance filters: the depth and its square, or the two warped depths and their squares of the exponential variance filter. Every read of them names the linear sampler, since OpenGL ES and WebGL2 count a texture once for each sampler that a stage reads it through.
layout(binding=7) uniform texture2DArray haylen_shadow_layers;
#endif
#ifdef HAYLEN_OCCLUSION
// The occlusion image of the view, the share of the light of the sky that reaches each pixel in its red channel and the shares of the direct light of the lights with contact shadows in the others, which the effects of the view wrote at its size, and the images of the reflections and the indirect light of the view, light without exposure premultiplied by the share in their alpha that it replaces of the light of the sky, which read at each pixel through the sampler of single texels. A view whose effects write neither of them binds an image of one black texel in its place, which every pixel reads. The images of a pass of two views are arrays of a layer for each eye, which each fragment reads at the layer of its eye.
#ifdef HAYLEN_STEREO
layout(binding=8) uniform texture2DArray haylen_view_occlusion;
layout(binding=11) uniform texture2DArray haylen_view_reflections;
layout(binding=12) uniform texture2DArray haylen_view_indirect;
#define haylen_screen_texel(image, pixel) texelFetch(sampler2DArray(image, haylen_nearest_sampler), ivec3(pixel, haylen_stereo_layer), 0)
#define haylen_screen_last(image) (textureSize(sampler2DArray(image, haylen_nearest_sampler), 0).xy - 1)
#else
layout(binding=8) uniform texture2D haylen_view_occlusion;
layout(binding=11) uniform texture2D haylen_view_reflections;
layout(binding=12) uniform texture2D haylen_view_indirect;
#define haylen_screen_texel(image, pixel) texelFetch(sampler2D(image, haylen_nearest_sampler), pixel, 0)
#define haylen_screen_last(image) (textureSize(sampler2D(image, haylen_nearest_sampler), 0) - 1)
#endif
#endif
#ifdef HAYLEN_TRANSMISSION
// The copy of the light of the view that the transmissive surfaces show behind them, the light times the exposure of the view, kept compressed in a view of 8 bits, with smaller mip levels that blur it for rough surfaces, and the turn of the world into the clip space of the view and the row that gives the depth of a point along its camera, with the size of the view in pixels and the count of the mip levels of the copy in its fourth number. A pass of two views takes the turn and the row of each eye and a copy with a layer for each eye, which each fragment reads at the layer of its eye.
#ifdef HAYLEN_STEREO
layout(binding=5) uniform haylen_surface_transmission {
    mat4 haylen_transmission_eye_view_projection[2];
    vec4 haylen_transmission_eye_depth_row[2];
    vec4 haylen_transmission_pixels;
};
layout(binding=13) uniform texture2DArray haylen_view_copy;
#define haylen_transmission_view_projection haylen_transmission_eye_view_projection[haylen_stereo_layer]
#define haylen_transmission_depth_row haylen_transmission_eye_depth_row[haylen_stereo_layer]
#define haylen_view_copy_lod(place, level) textureLod(sampler2DArray(haylen_view_copy, haylen_view_copy_sampler), vec3(place, float(haylen_stereo_layer)), level)
#else
layout(binding=5) uniform haylen_surface_transmission {
    mat4 haylen_transmission_view_projection;
    vec4 haylen_transmission_depth_row;
    vec4 haylen_transmission_pixels;
};
layout(binding=13) uniform texture2D haylen_view_copy;
#define haylen_view_copy_lod(place, level) textureLod(sampler2D(haylen_view_copy, haylen_view_copy_sampler), place, level)
#endif
layout(binding=11) uniform sampler haylen_view_copy_sampler;
#endif

#ifdef HAYLEN_LIT
// A perfect mirror would reflect a light of no size as a point of endless brightness, so the highlight keeps the width of a roughness of about 0.045.
const float kHaylenMinAlpha = 0.002;

// The share of the change of the normal across a pixel that widens the highlight, and the most it widens it, as squared roughness.
const float kHaylenNormalVariance = 0.15;
const float kHaylenMaxWidening = 0.2;

// Widens the roughness by how much the normal turns across the pixel, from the creases of a normal texture or the curve of a mesh, so a highlight narrower than a pixel spreads over it instead of sparkling as the surface moves.
float haylen_filter_roughness(float roughness, vec3 n) {
    vec3 across = dFdx(n);
    vec3 down = dFdy(n);
    float variance = kHaylenNormalVariance * (dot(across, across) + dot(down, down));
    float alpha = roughness * roughness;
    float widened = clamp(alpha * alpha + min(2.0 * variance, kHaylenMaxWidening), 0.0, 1.0);
    return sqrt(sqrt(widened));
}

// The share of the light of a sky of one radiance around the surface that the reflection of GGX sends toward the eye, as a scale of the reflectance at normal incidence and a bias, from the integral over the hemisphere that the second layer of the table of the rectangle lights holds across the roughness and the angle of the view: the share that the reflection keeps and the share of it that Fresnel adds toward a grazing view.
vec2 haylen_reflect_sky(float n_dot_v, float roughness) {
    vec2 cell = vec2(roughness, sqrt(1.0 - clamp(n_dot_v, 0.0, 1.0))) * 63.0;
    vec2 shares = haylen_ltc_lookup(1, cell).xy;
    return vec2(shares.x - shares.y, shares.y);
}

// The share of the reflection of the sky that the occlusion of a point leaves, narrower than the share of its diffuse light, since a smooth surface reflects the sky from one direction.
float haylen_occlude_reflection(float n_dot_v, float roughness, float occlusion) {
    return clamp(pow(max(n_dot_v + occlusion, 0.0), exp2(-16.0 * roughness - 1.0)) - 1.0 + occlusion, 0.0, 1.0);
}

// The layers of a lit surface over its metallic and roughness model, which `HaylenSurface` of `haylen/3d/surface3d.glsl` gives, and which a surface without them leaves at values that change nothing: the strength and the color of the reflection of a dielectric at a head-on view, a clear coat with its roughness and normal, a sheen with its color and roughness, a thin film with its strength, index of refraction and thickness in nanometers, the stretch of the highlight from 0 to 1 along a direction of the surface in the world, which a surface with a stretch gives, the diffuse light that passes through the surface from behind with its color, the share of the transmission that scatters into diffuse light with its color and its anisotropy, which sends it back toward the light at -1 and through the surface at 1, and the subsurface scattering with its share, its color, which tints the base color, its radius in meters for each color, the anisotropy of its scattering, the curve of the surface in 1 over meters, which the light under it wraps around, the thickness in meters that the light behind it crosses at least, the shading model of the surface with the bands and the softness of the edges of a toon surface and how far the highlights of hair shift along its strands, and the share of the reflection of its base that goes back toward the light, which leaves the clear coat, the sheen and the light that passes through as they are.
struct HaylenLayers {
    float specular;
    vec3 specular_color;
    float clearcoat;
    float clearcoat_roughness;
    vec3 clearcoat_normal;
    vec3 sheen_color;
    float sheen_roughness;
    float iridescence;
    float iridescence_ior;
    float iridescence_thickness;
    float anisotropy;
    vec3 anisotropy_direction;
    float diffuse_transmission;
    vec3 diffuse_transmission_color;
    float transmission_scatter;
    vec3 transmission_scatter_color;
    float transmission_scatter_anisotropy;
    float subsurface;
    vec3 subsurface_color;
    vec3 subsurface_radius;
    float subsurface_anisotropy;
    float subsurface_curvature;
    float subsurface_thickness;
    int shading;
    float toon_bands;
    float toon_softness;
    float hair_shift;
    float retroreflection;
};

// What every light of a point reflects, worked out once for the point: the diffuse color and the reflectance at a head-on and a grazing view with the width of the highlight, the share of the light of a sky of one radiance that the reflection sends toward the eye as a scale of the reflectance at a head-on view and a bias, and the scale that gives the reflection back the light that it loses between the microfacets of a rough surface, and with the layers the reflectance of the thin film, the frame and widths of a stretched highlight, the clear coat with the share of the light under it that it lets through, the sheen with the share of the light under it that it lets through, the diffuse light that passes from behind with its share in its color, and the light that scatters under the surface with its color, how far it wraps past the edge between light and shadow for each color, its radius, its anisotropy and the thickness that the light behind it crosses at least, and the shading model with the bands and the softness of a toon surface, the shift of the highlights of hair and the color of the hair that tints its second highlight, and the share of the retroreflection of the base. A simple surface keeps the sharpness of its highlight of Blinn and Phong, or -1 for a surface of Lambert, which shows none.
struct HaylenLobes {
    vec3 diffuse_color;
    vec3 f0;
    vec3 f90;
    float alpha;
    vec2 sky_share;
    vec3 energy;
#ifdef HAYLEN_SIMPLE
    float shininess;
#endif
#ifdef HAYLEN_LAYERS
    vec3 film;
    float iridescence;
    float anisotropy;
    vec3 along;
    vec3 across;
    float alpha_along;
    float alpha_across;
    float clearcoat;
    vec3 clearcoat_normal;
    float clearcoat_alpha;
    float clearcoat_cover;
    vec3 sheen_color;
    float sheen_roughness;
    float sheen_share;
    float sheen_cover;
    vec3 transmitted_color;
    vec3 scatter_color;
    vec3 scatter_wrap;
    vec3 scatter_radius;
    float scatter_anisotropy;
    float scatter_thickness;
    int shading;
    float toon_bands;
    float toon_softness;
    float hair_shift;
    vec3 hair_color;
    float retroreflection;
#endif
};

vec3 haylen_fresnel(HaylenLobes lobes, float v_dot_h) {
    vec3 fresnel = haylen_fresnel_schlick(lobes.f0, lobes.f90, v_dot_h);
#ifdef HAYLEN_LAYERS
    fresnel = mix(fresnel, lobes.film, lobes.iridescence);
#endif
    return fresnel;
}

#ifdef HAYLEN_LAYERS
// The turn of the colors of the space XYZ into the primaries of sRGB.
const mat3 kHaylenXyzToSrgb = mat3(3.2404542, -0.9692660, 0.0556434, -1.5371385, 1.8760108, -0.2040259, -0.4985314, 0.0415560, 1.0572252);

// The colors that the light of a path difference in nanometers takes through the sensitivity of the eye, with the shift of its phase for each color.
vec3 haylen_film_sensitivity(float difference, vec3 shift) {
    float phase = 2.0 * kHaylenPi * difference * 1e-9;
    vec3 value = vec3(5.4856e-13, 4.4201e-13, 5.2481e-13);
    vec3 position = vec3(1.6810e+06, 1.7953e+06, 2.2084e+06);
    vec3 spread = vec3(4.3278e+09, 9.3046e+09, 6.6121e+09);
    vec3 xyz = value * sqrt(2.0 * kHaylenPi * spread) * cos(position * phase + shift) * exp(-phase * phase * spread);
    xyz.x += 9.7470e-14 * sqrt(2.0 * kHaylenPi * 4.5282e+09) * cos(2.2399e+06 * phase + shift.x) * exp(-4.5282e+09 * phase * phase);
    return kHaylenXyzToSrgb * (xyz / 1.0685e-7);
}

float haylen_squared_reflectance(float inside, float outside) {
    float share = (inside - outside) / (inside + outside);
    return share * share;
}

// The reflectance of a thin film of the index of refraction and the thickness in nanometers over a surface of the reflectance at a head-on view, seen at the cosine of the view, through the interference of the light that the film reflects twice.
vec3 haylen_film_reflectance(float film_ior, float thickness, float cosine, vec3 f0) {
    float ior = mix(1.0, film_ior, smoothstep(0.0, 0.03, thickness));
    float sine2 = (1.0 - cosine * cosine) / (ior * ior);
    if (sine2 >= 1.0) {
        return vec3(1.0);
    }

    float inner_cosine = sqrt(1.0 - sine2);
    float r12 = haylen_squared_reflectance(ior, 1.0);
    float grazing = 1.0 - cosine;
    float first = r12 + (1.0 - r12) * grazing * grazing * grazing * grazing * grazing;
    float passed = 1.0 - first;
    float phase12 = ior < 1.0 ? kHaylenPi : 0.0;
    vec3 root = sqrt(clamp(f0, vec3(0.0), vec3(0.9999)));
    vec3 base_ior = (1.0 + root) / (1.0 - root);
    vec3 r1 = (base_ior - ior) / (base_ior + ior);
    r1 *= r1;
    float inner_grazing = 1.0 - inner_cosine;
    vec3 second = r1 + (1.0 - r1) * inner_grazing * inner_grazing * inner_grazing * inner_grazing * inner_grazing;
    vec3 phase23 = vec3(base_ior.x < ior ? kHaylenPi : 0.0, base_ior.y < ior ? kHaylenPi : 0.0, base_ior.z < ior ? kHaylenPi : 0.0);
    float difference = 2.0 * ior * thickness * inner_cosine;
    vec3 phase = vec3(kHaylenPi - phase12) + phase23;
    vec3 both = clamp(first * second, vec3(1e-5), vec3(0.9999));
    vec3 reflected = passed * passed * second / (1.0 - both);
    vec3 result = first + reflected;
    vec3 order = reflected - passed;
    for (int m = 1; m <= 2; ++m) {
        order *= sqrt(both);
        result += order * 2.0 * haylen_film_sensitivity(float(m) * difference, float(m) * phase);
    }
    return max(result, vec3(0.0));
}

// The sheen of cloth and dust, by a distribution of fibers that stand out of the surface, and the share of the light of a sky of one radiance that it sends toward the eye, the integral of that reflection over the hemisphere, which the second layer of the table of the rectangle lights holds across the roughness and the angle of the view.
float haylen_sheen_distribution(float n_dot_h, float roughness) {
    float inverse = 1.0 / max(roughness * roughness, 1e-3);
    float sine2 = max(1.0 - n_dot_h * n_dot_h, 0.0078125);
    return (2.0 + inverse) * pow(sine2, inverse * 0.5) / (2.0 * kHaylenPi);
}

float haylen_sheen_albedo(float n_dot_v, float roughness) {
    vec2 cell = vec2(roughness, sqrt(1.0 - clamp(n_dot_v, 0.0, 1.0))) * 63.0;
    return haylen_ltc_lookup(1, cell).w;
}

// The view that a retroreflective base reflects toward, the reflection of the view about the normal, which turns the reflection of a mirror into a reflection back toward the light at the same cosine of the view.
vec3 haylen_retro_view(vec3 n, vec3 v) {
    return 2.0 * n * dot(v, n) - v;
}

// The reflection of GGX stretched along a direction of the surface: the distribution and the visibility of Smith with a width along it and a width across it.
float haylen_stretched_reflection(HaylenLobes lobes, vec3 n, vec3 v, vec3 l, vec3 h, float n_dot_l, float n_dot_v) {
    float at = lobes.alpha_along;
    float ab = lobes.alpha_across;
    float a2 = at * ab;
    vec3 f = vec3(ab * dot(lobes.along, h), at * dot(lobes.across, h), a2 * max(dot(n, h), 0.0));
    float w2 = a2 / dot(f, f);
    float distribution = a2 * w2 * w2 / kHaylenPi;
    float view_term = n_dot_l * length(vec3(at * dot(lobes.along, v), ab * dot(lobes.across, v), n_dot_v));
    float light_term = n_dot_v * length(vec3(at * dot(lobes.along, l), ab * dot(lobes.across, l), n_dot_l));
    return distribution * clamp(0.5 / (view_term + light_term), 0.0, 1.0);
}
#endif

// The share of a pixel that the reflection of a smooth clear coat of an index of refraction of 1.5 reflects at a cosine.
float haylen_clearcoat_fresnel(float cosine) {
    float grazing = 1.0 - clamp(cosine, 0.0, 1.0);
    float grazing2 = grazing * grazing;
    return 0.04 + 0.96 * grazing2 * grazing2 * grazing;
}

// What the lights reflect from a point: the diffuse color that the metallic share and the transmission leave, the reflectance at a head-on view that the index of refraction gives a dielectric, 0.04 for the default of 1.5, tinted and scaled by the specular layer, and the base color of a metal, and with the layers the rest of the lobes at the cosine of the view.
HaylenLobes haylen_make_lobes(vec3 n, vec3 v, vec3 base, float metallic, float roughness, float transmission, float ior, HaylenLayers layers) {
    HaylenLobes lobes;
    float reflectance = (ior - 1.0) / (ior + 1.0);
    vec3 dielectric = min(vec3(reflectance * reflectance) * layers.specular_color, vec3(1.0)) * layers.specular;
#ifdef HAYLEN_SIMPLE
    // A simple surface scatters all of its base color, a metal too, since it reflects no sky, and its highlight of Blinn and Phong takes the sharpness that the roughness gives the highlight of GGX.
    lobes.diffuse_color = base;
    lobes.f0 = mix(dielectric, base, metallic);
    lobes.f90 = lobes.f0;
    lobes.alpha = max(roughness * roughness, kHaylenMinAlpha);
    lobes.sky_share = vec2(0.0);
    lobes.energy = vec3(1.0);
    lobes.shininess = layers.shading == kHaylenShadingBlinnPhong ? 2.0 / (lobes.alpha * lobes.alpha) - 2.0 : -1.0;
#else
    lobes.diffuse_color = base * (1.0 - metallic) * (1.0 - transmission);
    lobes.f0 = mix(dielectric, base, metallic);
    lobes.f90 = mix(vec3(layers.specular), vec3(1.0), metallic);
    lobes.alpha = max(roughness * roughness, kHaylenMinAlpha);

    // The reflection of GGX follows one bounce of the light, so a rough surface loses the light that bounces between its microfacets before it leaves. The reflection gives it back by the share that a white surface loses, tinted by the reflectance, as the multiple scattering of the microfacets does.
    float n_dot_v = max(dot(n, v), 1e-4);
    lobes.sky_share = haylen_reflect_sky(n_dot_v, roughness);
    lobes.energy = haylen_multiple_scattering(lobes.f0, lobes.sky_share);
#ifdef HAYLEN_LAYERS
    lobes.iridescence = layers.iridescence;
    lobes.film = layers.iridescence > 0.0 ? haylen_film_reflectance(layers.iridescence_ior, layers.iridescence_thickness, n_dot_v, lobes.f0) : lobes.f0;
    lobes.anisotropy = layers.anisotropy;
    lobes.along = normalize(layers.anisotropy_direction - n * dot(n, layers.anisotropy_direction) + n * 1e-6);
    lobes.across = cross(n, lobes.along);
    lobes.alpha_along = mix(lobes.alpha, 1.0, layers.anisotropy * layers.anisotropy);
    lobes.alpha_across = lobes.alpha;
    lobes.clearcoat = layers.clearcoat;
    lobes.clearcoat_normal = layers.clearcoat_normal;
    lobes.clearcoat_alpha = max(layers.clearcoat_roughness * layers.clearcoat_roughness, kHaylenMinAlpha);
    lobes.clearcoat_cover = 1.0 - layers.clearcoat * haylen_clearcoat_fresnel(dot(layers.clearcoat_normal, v));
    lobes.sheen_color = layers.sheen_color;
    lobes.sheen_roughness = max(layers.sheen_roughness, 0.07);

    // The light that the sheen takes leaves the layers under it the rest, and a surface without a sheen reads no share.
    float sheen_strength = max(max(layers.sheen_color.r, layers.sheen_color.g), layers.sheen_color.b);
    lobes.sheen_share = sheen_strength > 0.0 ? haylen_sheen_albedo(n_dot_v, lobes.sheen_roughness) : 0.0;
    lobes.sheen_cover = 1.0 - sheen_strength * lobes.sheen_share;

    // The diffuse transmission takes its share of the diffuse light to the back of the surface, and the scatter of the transmission splits its share of the light that passes into diffuse light toward the back and the front by its anisotropy.
    float scattered = transmission * layers.transmission_scatter * (1.0 - metallic);
    float through = (1.0 + layers.transmission_scatter_anisotropy) * 0.5;
    lobes.transmitted_color = layers.diffuse_transmission_color * (layers.diffuse_transmission * (1.0 - metallic) * (1.0 - transmission)) + layers.transmission_scatter_color * (scattered * through);

    // The subsurface takes its share of the diffuse light, and the light under it wraps past the edge between light and shadow by as much as its radius spans of the curve of the surface.
    lobes.scatter_color = base * layers.subsurface_color * (layers.subsurface * (1.0 - metallic) * (1.0 - transmission));
    lobes.diffuse_color *= (1.0 - layers.subsurface) * (1.0 - layers.diffuse_transmission);
    lobes.diffuse_color += layers.transmission_scatter_color * (scattered * (1.0 - through));
    lobes.scatter_wrap = clamp(layers.subsurface_radius * layers.subsurface_curvature, 0.0, 1.0);
    lobes.scatter_radius = max(layers.subsurface_radius, vec3(1e-5));
    lobes.scatter_anisotropy = layers.subsurface_anisotropy;
    lobes.scatter_thickness = layers.subsurface_thickness;
    lobes.shading = layers.shading;
    lobes.toon_bands = max(layers.toon_bands, 1.0);
    lobes.toon_softness = clamp(layers.toon_softness, 0.0, 1.0);
    lobes.hair_shift = layers.hair_shift;
    lobes.hair_color = base;
    lobes.retroreflection = layers.retroreflection;
#endif
#endif
    return lobes;
}

#ifdef HAYLEN_LAYERS
// The shade of a toon surface where the cosine between its normal and a light is `n_dot_l`: the cosine stepped into bands from dark at the edge of the light to its full light, each edge as soft as its softness, while one band is lit whole.
vec3 haylen_toon_steps(float n_dot_l, float bands, float softness) {
    if (bands < 1.5) {
        return vec3(1.0);
    }

    float level = n_dot_l * bands;
    float band = floor(level);
    float edge = clamp((level - band - 1.0) / max(softness, 1e-3) + 1.0, 0.0, 1.0);
    return vec3(min((band + edge) / (bands - 1.0), 1.0));
}

// The shade that a toon surface takes from each light, by the steps of its bands or by the ramp of a source that defines the hook, which `haylen/3d/surface3d.glsl` gives after the hooks of the source.
vec3 haylen_toon_ramp(float n_dot_l, float bands, float softness);

// The light that a toon surface sends toward the eye for each lux that reaches it along `l`: the diffuse light of Lambert in the shades of its ramp, and a highlight of GGX turned into a spot of half the brightness of its peak where the highlight passes half its peak, so the shape of the light stays while its shades turn flat.
vec3 haylen_reflect_toon(HaylenLobes lobes, vec3 n, vec3 v, vec3 l) {
    float n_dot_l = dot(n, l);
    if (n_dot_l <= 0.0) {
        return vec3(0.0);
    }

    vec3 shade = haylen_toon_ramp(n_dot_l, lobes.toon_bands, lobes.toon_softness);
    vec3 h = normalize(l + v);
    float n_dot_v = max(dot(n, v), 0.0001);
    float peak = haylen_distribution_ggx(1.0, lobes.alpha);
    float shape = haylen_distribution_ggx(max(dot(n, h), 0.0), lobes.alpha) / peak;
    float spot = clamp((shape - 0.5) / max(lobes.toon_softness, 1e-3) + 0.5, 0.0, 1.0);
    vec3 fresnel = haylen_fresnel(lobes, max(dot(v, h), 0.0));
    vec3 highlight = fresnel * (spot * 0.5 * peak * haylen_visibility_smith(n_dot_l, n_dot_v, lobes.alpha) * n_dot_l);
    return (1.0 - fresnel) * lobes.diffuse_color * shade / kHaylenPi + highlight;
}

// How much a strand along `along` reflects toward the half vector `h`, the sine of the angle between them raised to the sharpness of the highlight and scaled so its energy stays as the sharpness changes.
float haylen_strand_highlight(vec3 along, vec3 h, float sharpness) {
    float along_h = dot(along, h);
    float sine = sqrt(max(1.0 - along_h * along_h, 0.0));
    return (sharpness + 2.0) / (2.0 * kHaylenPi) * pow(sine, sharpness);
}

// The light that hair sends toward the eye for each lux that reaches it along `l`, with its strands along the direction of the stretch of the surface: a diffuse share that wraps around each strand, a white highlight that the strands shift toward their roots by the shift and a wider one tinted by the color of the hair that they shift toward their tips, each as sharp as the roughness allows.
vec3 haylen_reflect_hair(HaylenLobes lobes, vec3 n, vec3 v, vec3 l) {
    float n_dot_l = dot(n, l);
    float wrapped = clamp((n_dot_l + 0.5) / 2.25, 0.0, 1.0);
    vec3 result = lobes.diffuse_color * (wrapped / kHaylenPi);
    if (n_dot_l <= 0.0) {
        return result;
    }

    vec3 h = normalize(l + v);
    float sharpness = 2.0 / (lobes.alpha * lobes.alpha) - 2.0;
    float primary = haylen_strand_highlight(normalize(lobes.along + n * lobes.hair_shift), h, sharpness);
    float secondary = haylen_strand_highlight(normalize(lobes.along - n * lobes.hair_shift), h, sharpness * 0.25);
    vec3 fresnel = haylen_fresnel(lobes, max(dot(v, h), 0.0));
    return result + (fresnel * primary + fresnel * lobes.hair_color * secondary) * n_dot_l;
}
#endif

// The light that the base of a point reflects from a light along `l` that lies above it toward `v`, its diffuse light and its reflection, under the layers over it.
vec3 haylen_reflect_base(HaylenLobes lobes, vec3 n, vec3 v, vec3 l, float n_dot_l) {
    vec3 h = normalize(l + v);
    float n_dot_v = max(dot(n, v), 0.0001);
    vec3 fresnel = haylen_fresnel(lobes, max(dot(v, h), 0.0));
    float specular = 0.0;
#ifdef HAYLEN_LAYERS
    if (lobes.anisotropy > 0.0) {
        specular = haylen_stretched_reflection(lobes, n, v, l, h, n_dot_l, n_dot_v);
    } else {
        specular = haylen_distribution_ggx(max(dot(n, h), 0.0), lobes.alpha) * haylen_visibility_smith(n_dot_l, n_dot_v, lobes.alpha);
    }
#else
    specular = haylen_distribution_ggx(max(dot(n, h), 0.0), lobes.alpha) * haylen_visibility_smith(n_dot_l, n_dot_v, lobes.alpha);
#endif
    vec3 diffuse = (1.0 - fresnel) * lobes.diffuse_color / kHaylenPi;
    return (diffuse + fresnel * (specular * lobes.energy)) * n_dot_l;
}

// The light that the surface sends toward the eye for each lux that reaches it along `l`: the diffuse share of Lambert that the Fresnel reflection leaves, and the specular reflection of GGX with the light it loses between its microfacets given back, with the layers stretched along a direction, under a sheen and a clear coat, with the diffuse light that passes from behind and the light under a scattering surface, which wraps past the edge between light and shadow and keeps its energy as it does.
vec3 haylen_reflect_light(HaylenLobes lobes, vec3 n, vec3 v, vec3 l) {
#ifdef HAYLEN_SIMPLE
    // The diffuse light of Lambert, and the highlight of Blinn and Phong scaled so its energy stays as its sharpness changes.
    float facing = max(dot(n, l), 0.0);
    vec3 reflected = lobes.diffuse_color / kHaylenPi;
    if (lobes.shininess >= 0.0) {
        float along = max(dot(n, normalize(l + v)), 1e-4);
        reflected += lobes.f0 * ((lobes.shininess + 8.0) / (8.0 * kHaylenPi) * pow(along, lobes.shininess));
    }
    return reflected * facing;
#else
#ifdef HAYLEN_LAYERS
    if (lobes.shading == kHaylenShadingToon) {
        return haylen_reflect_toon(lobes, n, v, l);
    }
    if (lobes.shading == kHaylenShadingHair) {
        return haylen_reflect_hair(lobes, n, v, l);
    }
#endif
    float n_dot_l = dot(n, l);
    vec3 result = vec3(0.0);
    if (n_dot_l > 0.0) {
        result = haylen_reflect_base(lobes, n, v, l, n_dot_l);
#ifdef HAYLEN_LAYERS
        // A retroreflective base reflects as it would toward the reflection of the view about the normal, so its highlight sits where the light comes from.
        if (lobes.retroreflection > 0.0) {
            result = mix(result, haylen_reflect_base(lobes, n, haylen_retro_view(n, v), l, n_dot_l), lobes.retroreflection);
        }
#endif
    }
#ifdef HAYLEN_LAYERS
    vec3 h = normalize(l + v);
    float n_dot_v = max(dot(n, v), 0.0001);
    float v_dot_h = max(dot(v, h), 0.0);
    vec3 fresnel = haylen_fresnel(lobes, v_dot_h);
    vec3 wrap = lobes.scatter_wrap;
    vec3 wrapped = clamp((n_dot_l + wrap) / ((1.0 + wrap) * (1.0 + wrap)), 0.0, 1.0);
    result += (1.0 - fresnel) * lobes.scatter_color * wrapped / kHaylenPi;
    if (n_dot_l < 0.0) {
        result += lobes.transmitted_color * (-n_dot_l / kHaylenPi);
    }
    if (n_dot_l > 0.0) {
        float sheen = haylen_sheen_distribution(max(dot(n, h), 0.0), lobes.sheen_roughness) / (4.0 * (n_dot_l + n_dot_v - n_dot_l * n_dot_v));
        result = result * lobes.sheen_cover + lobes.sheen_color * (sheen * n_dot_l);
    }
    float coat_n_dot_l = dot(lobes.clearcoat_normal, l);
    result *= lobes.clearcoat_cover;
    if (lobes.clearcoat > 0.0 && coat_n_dot_l > 0.0) {
        float coat_n_dot_v = max(dot(lobes.clearcoat_normal, v), 0.0001);
        float coat = haylen_distribution_ggx(max(dot(lobes.clearcoat_normal, h), 0.0), lobes.clearcoat_alpha) * haylen_visibility_smith(coat_n_dot_l, coat_n_dot_v, lobes.clearcoat_alpha);
        result += vec3(lobes.clearcoat * haylen_clearcoat_fresnel(v_dot_h) * coat * coat_n_dot_l);
    }
#endif
    return result;
#endif
}

#ifdef HAYLEN_LAYERS
// The light that reaches a scattering surface from behind along `l` and leaves toward the eye, over the thickness in meters that it crosses: each color fades over its radius, and the light turns toward the eye by the phase of Henyey and Greenstein of the anisotropy, scaled so that light that scatters every way keeps all of it, then passes the sheen and the clear coat.
vec3 haylen_scatter_through(HaylenLobes lobes, vec3 n, vec3 v, vec3 l, float thickness) {
    float behind = -dot(n, l);
    if (behind <= 0.0) {
        return vec3(0.0);
    }

    float g = lobes.scatter_anisotropy;
    float turn = 1.0 + g * g - 2.0 * g * dot(v, -l);
    float phase = (1.0 - g * g) / (turn * sqrt(turn));
    vec3 passed = exp(-thickness / lobes.scatter_radius);
    return lobes.scatter_color * passed * (phase * behind * lobes.sheen_cover * lobes.clearcoat_cover / kHaylenPi);
}
#endif

// A point or spot light fades with the square of its distance, as glTF asks, and to 0 at its range, smoothly enough that no edge shows.
float haylen_fade_with_distance(float distance, float range) {
    float ratio = distance / range;
    float ratio2 = ratio * ratio;
    float window = clamp(1.0 - ratio2 * ratio2, 0.0, 1.0);
    return window * window / max(distance * distance, 0.0001);
}

#ifdef HAYLEN_SHADOWS
// The share of a texel that the lookups of the shadows move along the normal of a surface edge on to the light, times the normal bias of the light.
const float kHaylenShadowOffset = 0.5;

// The steepest plane that the lookups of the shadows follow, as the tangent of its angle to the light, about 84 degrees, past which a surface takes almost no light and the depth of its plane would run away.
const float kHaylenMaxShadowSlope = 10.0;

// Nine lookups of the hardware comparison of depths at the one level of the atlas, which the loops of the lights may run without the slopes of a pixel, each the bilinear blend of four texels, weighted into a tent five texels wide around the point, so the edge of a shadow fades over its texels as a penumbra instead of showing them. Each lookup compares the depth that the plane of the surface has at its own place, from the depth at the point and the slope of the plane, so a surface at any angle to the light never shadows itself inside the tent.
float haylen_filter_shadow(vec2 point, float depth, vec2 slope) {
    vec2 size = 1.0 / haylen_shadow_atlas_texel.xy;
    vec2 texels = point * size;
    vec2 base = floor(texels + 0.5);
    vec2 share = texels + 0.5 - base;
    base = (base - 0.5) * haylen_shadow_atlas_texel.xy;
    vec3 weights_x = vec3(4.0 - 3.0 * share.x, 7.0, 1.0 + 3.0 * share.x);
    vec3 offsets_x = vec3((3.0 - 2.0 * share.x) / weights_x.x - 2.0, (3.0 + share.x) / 7.0, share.x / weights_x.z + 2.0);
    vec3 weights_y = vec3(4.0 - 3.0 * share.y, 7.0, 1.0 + 3.0 * share.y);
    vec3 offsets_y = vec3((3.0 - 2.0 * share.y) / weights_y.x - 2.0, (3.0 + share.y) / 7.0, share.y / weights_y.z + 2.0);
    float lit = 0.0;
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 3; ++x) {
            vec2 place = base + vec2(offsets_x[x], offsets_y[y]) * haylen_shadow_atlas_texel.xy;
            float plane = depth + dot(slope, place - point);
            lit += weights_x[x] * weights_y[y] * textureLod(sampler2DShadow(haylen_shadow_atlas, haylen_shadow_sampler), vec3(place, plane), 0.0);
        }
    }
    return lit / 144.0;
}

// The number that the mode of the filter of a tile adds when its transparent casters fill its part of the transmittance map, which matches `kTransmittanceMode` of the shadow planner of the renderer.
const float kHaylenTransmittanceMode = 4.0;

// The light that the transparent casters of a tile let through to a point, at its place in the atlas and its depth there with the slope of its plane: four texels of the transmittance map around the place, each tinting where the point lies farther from the light than the nearest caster of the texel by more than the plane of the point climbs across a texel of the map, blended by their nearness, so the edge of a tinted shadow fades over a texel of the map and a transparent surface never tints itself.
vec3 haylen_shadow_tint(vec2 place, float depth, vec2 slope) {
    vec2 texel = haylen_shadow_atlas_texel.xy * 2.0;
    vec2 texels = place / texel - 0.5;
    vec2 base = floor(texels);
    vec2 share = texels - base;
    float climb = dot(abs(slope), texel);
    bool reversed = haylen_shadow_atlas_texel.z > 0.5;
    vec3 tint = vec3(0.0);
    for (int y = 0; y < 2; ++y) {
        for (int x = 0; x < 2; ++x) {
            vec4 stored = texelFetch(sampler2DArray(haylen_shadow_layers, haylen_linear_sampler), ivec3(ivec2(base) + ivec2(x, y), 0), 0);
            float behind = reversed ? stored.a - depth : depth - stored.a;
            float weight = (x == 0 ? 1.0 - share.x : share.x) * (y == 0 ? 1.0 - share.y : share.y);
            tint += (behind > climb ? stored.rgb : vec3(1.0)) * weight;
        }
    }
    return tint;
}

// The place of a point of the world in the atlas, with its depth.
vec3 haylen_project_shadow(int tile, vec3 point) {
    vec4 clip = haylen_shadow_matrices[tile] * vec4(point, 1.0);
    return clip.xyz / clip.w;
}
// The search for the casters in front of a point of the percentage-closer filter: the point itself, four points at half the reach of the tent and four at its reach, in texels of the tile.
const vec2 kHaylenContactSearch[9] = vec2[9](vec2(0.0, 0.0), vec2(1.25, 0.0), vec2(0.0, 1.25), vec2(-1.25, 0.0), vec2(0.0, -1.25), vec2(1.7678, 1.7678), vec2(-1.7678, 1.7678), vec2(-1.7678, -1.7678), vec2(1.7678, -1.7678));

// The half width of the tent of the percentage-closer filter in texels, which the penumbra of a shadow reaches as it widens away from where its caster meets it.
const float kHaylenTentReach = 2.5;

// The distance from the light of a depth of the tile: `b / (depth - a)` for the perspective of a spot or point light, and `(depth - a) / b` from the near plane of a cascade.
float haylen_shadow_distance(float depth, vec4 mode, bool perspective) {
    return perspective ? mode.w / (depth - mode.z) : (depth - mode.z) / mode.w;
}

// The half width in texels of the penumbra that a source of the size of the light casts over the distance from a caster to the point, by similar triangles: the radius of the source of a spot or point light over the distance of the caster from it, or the tangent of half the angle of the source of a directional light.
float haylen_penumbra(float receiver, float blocker, float texel, vec4 mode, bool perspective) {
    return perspective ? mode.y * (receiver - blocker) / (max(blocker, 1e-4) * texel) : (receiver - blocker) * mode.y / texel;
}

// The share of light of a penumbra up to the reach of the tent: one hardware comparison, the bilinear blend of four texels, for a penumbra of about a texel, which keeps an edge sharp where its caster meets it, blended into the tent as the penumbra widens to it.
float haylen_filter_penumbra(vec2 point, float depth, vec2 slope, float penumbra) {
    float hard = textureLod(sampler2DShadow(haylen_shadow_atlas, haylen_shadow_sampler), vec3(point, depth), 0.0);
    float soft = smoothstep(0.5, kHaylenTentReach, penumbra);
    if (soft <= 0.0) {
        return hard;
    }

    return mix(hard, haylen_filter_shadow(point, depth, slope), soft);
}

// The percentage-closer filter, which hardens where a caster meets the point: a search over the reach of the tent finds the casters in front of the point, whose mean distance from the light gives the penumbra that the size of the source of the light casts, from one texel at the contact to the tent away from it. A point without casters in reach takes all the light without the comparisons, and a light without a size casts a hard shadow at any distance.
float haylen_filter_contact(vec2 point, float depth, vec2 slope, vec4 info, vec4 mode, vec4 rect) {
    if (mode.y <= 0.0) {
        return haylen_filter_penumbra(point, depth, slope, 0.0);
    }

    bool perspective = info.y > 0.5;
    bool reversed = haylen_shadow_atlas_texel.z > 0.5;
    vec2 size = 1.0 / haylen_shadow_atlas_texel.xy;
    float blockers = 0.0;
    float found = 0.0;
    for (int index = 0; index < 9; ++index) {
        vec2 place = clamp(point + kHaylenContactSearch[index] * haylen_shadow_atlas_texel.xy, rect.xy, rect.zw);
        float stored = texelFetch(sampler2D(haylen_shadow_depths, haylen_nearest_sampler), ivec2(place * size), 0).r;
        float plane = depth + dot(slope, place - point);
        if (reversed ? stored > plane : stored < plane) {
            blockers += haylen_shadow_distance(stored, mode, perspective);
            found += 1.0;
        }
    }

    if (found < 0.5) {
        return 1.0;
    }

    float receiver = haylen_shadow_distance(depth, mode, perspective);
    float texel = perspective ? info.x * receiver : info.x;
    return haylen_filter_penumbra(point, depth, slope, haylen_penumbra(receiver, blockers / found, texel, mode, perspective));
}

// The lookups of the percentage-closer soft shadows: sixteen points spread evenly over a disk of radius 1, which turn by a noise of the pixel so the steps between their lookups blend into grain, the widest search for casters and the widest penumbra in texels of the tile.
const vec2 kHaylenSoftDisk[16] = vec2[16](vec2(-0.9420, -0.3991), vec2(0.9456, -0.7689), vec2(-0.0942, -0.9294), vec2(0.3450, 0.2939), vec2(-0.9159, 0.4577), vec2(-0.8154, -0.8791), vec2(-0.3828, 0.2768), vec2(0.9748, 0.7565), vec2(0.4432, -0.9751), vec2(0.5374, -0.4737), vec2(-0.2650, -0.4189), vec2(0.7920, 0.1909), vec2(-0.2419, 0.9971), vec2(-0.8141, 0.9144), vec2(0.1998, 0.7864), vec2(0.1438, -0.1410));
const float kHaylenMaxSoftSearch = 16.0;
const float kHaylenMaxPenumbra = 24.0;

// The percentage-closer soft shadows: a search over the disk through which the point sees the source of the light finds the casters in front of it, whose mean distance from the light gives the width of the penumbra by similar triangles, and the comparisons over a disk of that width blend into the share of light. A point without casters around it takes all the light, and a penumbra within the reach of the tent takes the hardening of the percentage-closer filter, so a shadow stays sharp where its caster touches it.
float haylen_filter_soft(vec2 point, float depth, vec2 slope, vec4 info, vec4 mode, vec4 rect) {
    bool perspective = info.y > 0.5;
    bool reversed = haylen_shadow_atlas_texel.z > 0.5;
    float receiver = haylen_shadow_distance(depth, mode, perspective);
    float texel = perspective ? info.x * receiver : info.x;
    float search = min(kHaylenMaxSoftSearch, max(perspective ? mode.y / texel : receiver * mode.y / texel, 1.0));
    vec2 size = 1.0 / haylen_shadow_atlas_texel.xy;
    float turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2831853;
    mat2 spin = mat2(cos(turn), sin(turn), -sin(turn), cos(turn));

    float blockers = 0.0;
    float found = 0.0;
    for (int index = 0; index < 16; ++index) {
        vec2 place = clamp(point + spin * kHaylenSoftDisk[index] * (search * haylen_shadow_atlas_texel.xy), rect.xy, rect.zw);
        float stored = texelFetch(sampler2D(haylen_shadow_depths, haylen_nearest_sampler), ivec2(place * size), 0).r;
        float plane = depth + dot(slope, place - point);
        if (reversed ? stored > plane : stored < plane) {
            blockers += haylen_shadow_distance(stored, mode, perspective);
            found += 1.0;
        }
    }

    if (found < 0.5) {
        return 1.0;
    }

    float penumbra = min(haylen_penumbra(receiver, blockers / found, texel, mode, perspective), kHaylenMaxPenumbra);
    if (penumbra <= kHaylenTentReach) {
        return haylen_filter_penumbra(point, depth, slope, penumbra);
    }

    float lit = 0.0;
    for (int index = 0; index < 16; ++index) {
        vec2 place = clamp(point + spin * kHaylenSoftDisk[index] * (penumbra * haylen_shadow_atlas_texel.xy), rect.xy, rect.zw);
        float plane = depth + dot(slope, place - point);
        lit += textureLod(sampler2DShadow(haylen_shadow_atlas, haylen_shadow_sampler), vec3(place, plane), 0.0);
    }
    return lit / 16.0;
}

// The smallest variance of the moments, which keeps flat surfaces from shadowing themselves, and the shares of light below which the variance filter and the exponential one cut the light that leaks around stacked casters.
const float kHaylenMinVariance = 0.00002;
const float kHaylenVarianceBleed = 0.25;
const float kHaylenExponentialBleed = 0.05;

// The upper bound of Chebyshev on the share of light past a depth, from the mean and the mean square of the depths around it.
float haylen_chebyshev(vec2 moments, float depth, float least, float bleed) {
    if (depth <= moments.x) {
        return 1.0;
    }

    float variance = max(moments.y - moments.x * moments.x, least);
    float apart = depth - moments.x;
    float share = variance / (variance + apart * apart);
    return clamp((share - bleed) / (1.0 - bleed), 0.0, 1.0);
}

// The variance filter reads the blurred moments of the depths at the point, each kept in two parts that add up, and the exponential one compares the depth warped up and down, whose sharper falls keep less light from leaking.
float haylen_filter_moments(vec2 place, float depth, bool exponential) {
    vec4 moments = textureLod(sampler2DArray(haylen_shadow_layers, haylen_linear_sampler), vec3(place, 1.0), 0.0);
    if (!exponential) {
        return haylen_chebyshev(moments.xy + moments.zw, depth, kHaylenMinVariance, kHaylenVarianceBleed);
    }

    float warped = depth * 2.0 - 1.0;
    float positive = exp(kHaylenMomentsExponent * warped);
    float negative = -exp(-kHaylenMomentsExponent * warped);
    float positive_least = kHaylenMinVariance * kHaylenMomentsExponent * positive;
    float negative_least = kHaylenMinVariance * kHaylenMomentsExponent * negative;
    float lit = haylen_chebyshev(moments.xy, positive, positive_least * positive_least, kHaylenExponentialBleed);
    return min(lit, haylen_chebyshev(moments.zw, negative, negative_least * negative_least, kHaylenExponentialBleed));
}

// The share of each color of the light of one tile that reaches the point, from 0 in shadow to 1 in light, through the filter of its light, tinted by the transparent casters in front of it where the tile holds any. The point moves toward the light by the depth bias of the light, in texels of the tile, and the depth of the plane of its surface around it comes from two points of the plane a texel away, so every lookup of the filter compares the depth of the surface at its own place. A share of a texel along the normal, which grows with the angle between the surface and the light, moves only the place of the lookups, for a curved surface whose plane leaves it inside the filter, and keeps the depth where it is, so the shadow keeps its length. The variance filters compare the distance of the point from a spot or point light, or its depth in a cascade.
vec3 haylen_sample_shadow(int tile, vec3 p, vec3 surface_normal, vec3 l, float distance) {
    vec4 info = haylen_shadow_tiles[tile];
    float texel = info.y > 0.5 ? info.x * distance : info.x;
    float facing = clamp(dot(surface_normal, l), 0.0, 1.0);
    float angle = sqrt(1.0 - facing * facing);
    vec3 receiver = p + l * (info.z * texel);
    vec3 coordinate = haylen_project_shadow(tile, receiver);

    vec3 side = abs(surface_normal.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 first = normalize(cross(surface_normal, side)) * texel;
    vec3 second = cross(surface_normal, first);
    vec3 one = haylen_project_shadow(tile, receiver + first) - coordinate;
    vec3 two = haylen_project_shadow(tile, receiver + second) - coordinate;
    float determinant = one.x * two.y - two.x * one.y;
    vec2 slope = abs(determinant) > 1e-12 ? vec2(one.z * two.y - two.z * one.y, one.x * two.z - two.x * one.z) / determinant : vec2(0.0);
    slope *= min(1.0, kHaylenMaxShadowSlope * facing / max(angle, 1e-4));

    // A texel of the tile holds the depth of its middle, which the plane leaves by its slope over half a texel and the blend of four texels by a whole one, so the depth moves toward the light by that much.
    float toward = haylen_project_shadow(tile, receiver + l * texel).z - coordinate.z;
    float spread = sign(toward) * dot(abs(slope), haylen_shadow_atlas_texel.xy);

    vec2 place = haylen_project_shadow(tile, receiver + surface_normal * (info.w * texel * kHaylenShadowOffset * angle)).xy;
    vec4 rect = haylen_shadow_rects[tile];
    vec2 clamped = clamp(place, rect.xy, rect.zw);
    float depth = coordinate.z + spread + dot(slope, clamped - coordinate.xy);
    vec4 mode = haylen_shadow_filters[tile];
    vec3 tint = vec3(1.0);
    if (mode.x > kHaylenTransmittanceMode - 0.5) {
        mode.x -= kHaylenTransmittanceMode;
        tint = haylen_shadow_tint(clamped, depth, slope);
    }
    // A constant stands alone in its condition, so the targets that compile its value leave the filter out of the variants without it.
    if (HAYLEN_MOMENTS) {
        if (mode.x > 1.5) {
            float cascade_depth = haylen_shadow_atlas_texel.z > 0.5 ? 1.0 - coordinate.z : coordinate.z;
            float compared = info.y > 0.5 ? (distance - info.z * texel) * mode.y : cascade_depth;
            return tint * haylen_filter_moments(clamped, compared, mode.x > 2.5);
        }
    }
    if (HAYLEN_PCSS) {
        if (mode.x > 0.5) {
            return tint * haylen_filter_soft(clamped, depth, slope, info, mode, rect);
        }
    }
    return tint * haylen_filter_contact(clamped, depth, slope, info, mode, rect);
}

// The cascade of the sun that holds a distance along the camera, or the last one past the far end of the others.
int haylen_sun_cascade(float depth) {
    int cascades = int(haylen_shadow_forward.w + 0.5);
    int cascade = cascades - 1;
    for (int index = 0; index < 4; ++index) {
        if (index < cascades && depth < haylen_shadow_splits[index]) {
            cascade = index;
            break;
        }
    }
    return cascade;
}

// The share of the light of the sun that reaches the point, from the cascade that holds its distance along the camera, blended into the next cascade near its far end and faded to full light near the end of the shadows.
vec3 haylen_sample_sun_shadow(int first, vec3 p, vec3 surface_normal, vec3 l) {
    float depth = dot(p - haylen_lights_eye(), haylen_shadow_forward.xyz);
    int cascades = int(haylen_shadow_forward.w + 0.5);
    if (depth >= haylen_shadow_fade.x) {
        return vec3(1.0);
    }

    int cascade = haylen_sun_cascade(depth);
    vec3 lit = haylen_sample_shadow(first + cascade, p, surface_normal, l, 1.0);
    float start = cascade == 0 ? 0.0 : haylen_shadow_splits[cascade - 1];
    float blend = clamp((depth - haylen_shadow_splits[cascade]) * haylen_shadow_fade.z / (haylen_shadow_splits[cascade] - start) + 1.0, 0.0, 1.0);
    if (blend > 0.0 && cascade + 1 < cascades) {
        lit = mix(lit, haylen_sample_shadow(first + cascade + 1, p, surface_normal, l, 1.0), blend);
    }

    float fade = clamp((haylen_shadow_fade.x - depth) * haylen_shadow_fade.y, 0.0, 1.0);
    return mix(vec3(1.0), lit, fade);
}

#ifdef HAYLEN_LAYERS
// The distance in meters that the light of a tile crosses inside its casters before it reaches a point: how far the point lies from the light past the nearest caster of its texel, which the light that scatters through a surface fades over, so a thin ear lets the light through and a head or another body in front of the light holds it back.
float haylen_shadow_thickness(int tile, vec3 p) {
    vec4 info = haylen_shadow_tiles[tile];
    vec4 mode = haylen_shadow_filters[tile];
    bool perspective = info.y > 0.5;
    vec3 coordinate = haylen_project_shadow(tile, p);
    vec4 rect = haylen_shadow_rects[tile];
    vec2 place = clamp(coordinate.xy, rect.xy, rect.zw);
    float stored = texelFetch(sampler2D(haylen_shadow_depths, haylen_nearest_sampler), ivec2(place / haylen_shadow_atlas_texel.xy), 0).r;
    return max(haylen_shadow_distance(coordinate.z, mode, perspective) - haylen_shadow_distance(stored, mode, perspective), 0.0);
}

// The distance that the light of the sun crosses inside its casters before it reaches a point, in the cascade that holds the point, or 0 past the end of the shadows.
float haylen_sun_shadow_thickness(int first, vec3 p) {
    float depth = dot(p - haylen_lights_eye(), haylen_shadow_forward.xyz);
    if (depth >= haylen_shadow_fade.x) {
        return 0.0;
    }

    return haylen_shadow_thickness(first + haylen_sun_cascade(depth), p);
}
#endif
#endif

// The integral of the clamped cosine over pi across the edge from one corner to the next of a polygon on the sphere of directions, as a vector whose z is the share of the edge, with a fitted form of the angle over its sine, divided by 2 pi, that holds its precision at every angle.
vec3 haylen_integrate_edge(vec3 from, vec3 to) {
    float x = dot(from, to);
    float y = abs(x);
    float a = 0.8543985 + (0.4965155 + 0.0145206 * y) * y;
    float b = 3.4175940 + (4.1616724 + y) * y;
    float v = a / b;
    float angle_over_sine = x > 0.0 ? v : 0.5 * inversesqrt(max(1.0 - x * x, 1e-7)) - v;
    return cross(from, to) * angle_over_sine;
}

// The share of a rectangle of four corners, around a point in the frame of a normal and a view, that the clamped cosine turned by the inverse matrix gathers, past the part of the rectangle below the horizon of the surface, which its corners cut away. The corners run clockwise seen from the point, so the lit side gathers a negative sum.
float haylen_integrate_rectangle(mat3 to_local, vec3 p, vec3 corners[4]) {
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
        sum += haylen_integrate_edge(previous, next);
        previous = next;
    }
    sum += haylen_integrate_edge(previous, first);
    return max(-sum.z, 0.0);
}

// The matrix that takes a direction of the world into the frame of a normal and a view, whose x runs along the view over the surface and whose z along the normal.
mat3 haylen_view_frame(vec3 n, vec3 v) {
    vec3 tangent = v - n * dot(v, n);
    tangent = dot(tangent, tangent) > 1e-8 ? normalize(tangent) : normalize(cross(n, abs(n.x) < 0.9 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0)));
    return transpose(mat3(tangent, cross(n, tangent), n));
}

// The share of the light of a rectangle that a surface gathers by the plain cosine of its diffuse light.
float haylen_gather_rectangle(vec3 n, vec3 v, vec3 p, vec3 corners[4]) {
    return haylen_integrate_rectangle(haylen_view_frame(n, v), p, corners);
}

// The reflection of GGX of the light of a rectangle through the linearly transformed cosine of the width of the highlight and the angle of the view, as the share of the light that it keeps and the share that Fresnel adds at a grazing view.
vec2 haylen_reflect_rectangle(vec3 n, vec3 v, vec3 p, float alpha, vec3 corners[4]) {
    // The table runs across the roughness and down the square root of 1 minus the cosine of the view, from the middle of its first cell to the middle of its last.
    vec2 cell = vec2(sqrt(alpha), sqrt(1.0 - clamp(dot(n, v), 0.0, 1.0))) * 63.0;
    vec4 matrix = haylen_ltc_lookup(0, cell);
    vec4 amplitude = haylen_ltc_lookup(1, cell);
    // The table keeps the inverse by its rows: its first row and first column, first row and last column, last row and first column and last row and last column, and its middle entry with the amplitudes.
    mat3 inverse = mat3(vec3(matrix.x, 0.0, matrix.z), vec3(0.0, amplitude.z, 0.0), vec3(matrix.y, 0.0, matrix.w));
    return amplitude.xy * haylen_integrate_rectangle(inverse * haylen_view_frame(n, v), p, corners);
}

#ifdef HAYLEN_LIGHTING
// The light that the `haylen_light` hook of a surface shader reflects toward the eye from one light, which `haylen/3d/surface3d.glsl` defines after the hooks of the source.
vec3 haylen_surface_light(vec3 direction, vec3 color, vec3 attenuation);
#endif

// The light that the surface reflects toward the eye from one light along `l`, of the color, held back by the attenuation of its distance, its cone and its shadows: by the shading model of the surface, or by the `haylen_light` hook of a surface shader whose variants take the feature `lighting`.
vec3 haylen_direct_light(HaylenLobes lobes, vec3 n, vec3 v, vec3 l, vec3 color, vec3 attenuation) {
#ifdef HAYLEN_LIGHTING
    return haylen_surface_light(l, color, attenuation);
#else
    return haylen_reflect_light(lobes, n, v, l) * (color * attenuation);
#endif
}

#ifdef HAYLEN_LAYERS
// The light that reaches a surface that shows only its shadows, as a luminance: without the shadows of its lights in the first number and with them in the second.
vec2 haylen_shadow_light = vec2(0.0);

const vec3 kHaylenShadowWeights = vec3(0.2126, 0.7152, 0.0722);

// Gathers one light of a cosine to the surface, with the share of it that its distance and its cone leave in `open` and the share that its shadows leave of that in `kept`.
void haylen_gather_shadow(float n_dot_l, vec3 color, float open, vec3 kept) {
    haylen_shadow_light += max(n_dot_l, 0.0) * vec2(open * dot(color, kHaylenShadowWeights), dot(color * kept, kHaylenShadowWeights));
}

// The share of the light of the surface that its shadows hold back, from 0 in full light to 1 where no light arrives.
float haylen_held_light() {
    return haylen_shadow_light.x > 0.0 ? clamp(1.0 - haylen_shadow_light.y / haylen_shadow_light.x, 0.0, 1.0) : 0.0;
}
#endif

// The light of a rectangle light, whose luminance reaches the point from every point of its lit side: the reflection of GGX, scaled by the share it keeps with the Fresnel reflection, and the diffuse light of a plain cosine, and with the layers the retroreflection of the base, the light of the thin film at a head-on view and the reflection of the clear coat over them. A rectangle light reflects the highlight of a stretched surface as wide along every direction and leaves the sheen unlit.
vec3 haylen_light_rectangle(int index, HaylenLobes lobes, vec3 n, vec3 v, vec3 p) {
    vec4 place = haylen_light_position(index);
    vec3 facing = haylen_light_direction(index).xyz;
    vec4 extra = haylen_light_extra(index);
    vec3 across = extra.xyz;
    vec3 up = normalize(cross(facing, across)) * extra.w;
    vec3 center = place.xyz;
    vec3 corners[4] = vec3[4](center - across - up, center + across - up, center + across + up, center - across + up);

    float diffuse = haylen_gather_rectangle(n, v, p, corners);
    float distance = length(center - p);
    float ratio = distance / place.w;
    float ratio2 = ratio * ratio;
    float window = clamp(1.0 - ratio2 * ratio2, 0.0, 1.0);

#ifdef HAYLEN_LAYERS
    // A rectangle light casts no shadows, so its light stays whole.
    if (lobes.shading == kHaylenShadingShadowOnly) {
        float reached = kHaylenPi * diffuse * window * window;
        haylen_gather_shadow(1.0, haylen_light_color(index).rgb, reached, vec3(reached));
        return vec3(0.0);
    }
#endif

    // The hook of a surface shader and a simple, toon or hair surface take the light of the rectangle from its center, with the energy that the rectangle gives a diffuse surface.
#ifdef HAYLEN_LIGHTING
    vec3 to_center = normalize(center - p);
    return haylen_surface_light(to_center, haylen_light_color(index).rgb, vec3(kHaylenPi * diffuse / max(dot(n, to_center), 1e-3) * window * window));
#else
#ifdef HAYLEN_SIMPLE
    vec3 to_center = normalize(center - p);
    vec3 lit = haylen_reflect_light(lobes, n, v, to_center) * (kHaylenPi * diffuse / max(dot(n, to_center), 1e-3));
#else
    vec2 shares = haylen_reflect_rectangle(n, v, p, lobes.alpha, corners);
    vec3 f0 = lobes.f0;
#ifdef HAYLEN_LAYERS
    if (lobes.retroreflection > 0.0) {
        shares = mix(shares, haylen_reflect_rectangle(n, haylen_retro_view(n, v), p, lobes.alpha, corners), lobes.retroreflection);
    }
    f0 = mix(f0, lobes.film, lobes.iridescence);
#endif
    vec3 lit = (f0 * shares.x + (lobes.f90 - f0) * shares.y) * lobes.energy + lobes.diffuse_color * diffuse;
#ifdef HAYLEN_LAYERS
    lit += lobes.scatter_color * diffuse;
    if (lobes.clearcoat > 0.0) {
        vec2 coat = haylen_reflect_rectangle(lobes.clearcoat_normal, v, p, lobes.clearcoat_alpha, corners);
        lit = lit * lobes.clearcoat_cover + vec3(lobes.clearcoat * (0.04 * coat.x + 0.96 * coat.y));
    }
    if (lobes.shading != kHaylenShadingStandard) {
        vec3 to_center = normalize(center - p);
        lit = haylen_reflect_light(lobes, n, v, to_center) * (kHaylenPi * diffuse / max(dot(n, to_center), 1e-3));
    }
#endif
#endif
    return lit * (haylen_light_color(index).rgb * window * window);
#endif
}

#ifdef HAYLEN_OCCLUSION
// The occlusion image of the light of the screen at the pixel, which the lit surface reads once.
vec4 haylen_screen_shares = vec4(1.0);

// The share of the direct light of a directional, point or spot light that its contact shadows, stencil volumes and planar shadows leave, from the channel of the occlusion image that its fourth extra names, or all of it for a light without them.
float haylen_contact_share(int index) {
    int channel = int(haylen_light_extra(index).w + 0.5);
    return channel == 1 ? haylen_screen_shares.g : (channel == 2 ? haylen_screen_shares.b : (channel == 3 ? haylen_screen_shares.a : 1.0));
}
#endif

// The direct light of a point or spot light, which fades with its distance and, for a spot, toward the edge of its cone, or for a point light with a profile by the share of its peak intensity that the profile sends toward the surface, and which the shadows of a light that casts them and its contact shadows hold back by the intensity of its shadows.
vec3 haylen_light_point(int index, HaylenLobes lobes, vec3 n, vec3 v, vec3 p, vec3 surface_normal) {
    vec4 place = haylen_light_position(index);
    vec3 to_light = place.xyz - p;
    float distance = length(to_light);
    vec3 l = to_light / max(distance, 0.0001);
    float fade = haylen_fade_with_distance(distance, place.w);
    vec4 extra = haylen_light_extra(index);
    int type = int(haylen_light_direction(index).w + 0.5);
    if (type == 2) {
        float along = clamp((dot(-l, haylen_light_direction(index).xyz) - extra.x) * extra.y, 0.0, 1.0);
        fade *= along * along;
    } else if (type == 1 && extra.x > 0.5) {
        fade *= haylen_light_profile(int(extra.x + 0.5) - 1, -l, haylen_light_direction(index).xyz, extra.y);
    }
    vec4 light_color = haylen_light_color(index);
#ifdef HAYLEN_LAYERS
    float open = fade;
#endif
#ifdef HAYLEN_OCCLUSION
    fade *= mix(1.0, haylen_contact_share(index), light_color.a);
#endif
    vec3 shaded = vec3(fade);
#ifdef HAYLEN_SHADOWS
    int shadow = int(extra.z + 0.5) - 1;
    if (shadow >= 0 && fade > 0.0) {
        // A point light keeps the six faces of its cube in turn, and the point looks in the face of the axis along which it lies farthest from the light.
        if (type == 1) {
            vec3 away = abs(to_light);
            int face = away.x >= away.y && away.x >= away.z ? (to_light.x < 0.0 ? 0 : 1) : (away.y >= away.z ? (to_light.y < 0.0 ? 2 : 3) : (to_light.z < 0.0 ? 4 : 5));
            shadow += face;
        }
        shaded *= mix(vec3(1.0), haylen_sample_shadow(shadow, p, surface_normal, l, distance), light_color.a);
    }
#endif
    vec3 color = light_color.rgb;
#ifdef HAYLEN_LAYERS
    if (lobes.shading == kHaylenShadingShadowOnly) {
        haylen_gather_shadow(dot(n, l), color, open, shaded);
        return vec3(0.0);
    }
#endif
    vec3 lit = haylen_direct_light(lobes, n, v, l, color, shaded);
#ifdef HAYLEN_LAYERS
    // The light behind a scattering surface passes through it whatever shadow its own body casts, over the thickness that the shadows of the light measure.
    if (fade > 0.0 && dot(n, l) < 0.0 && max(max(lobes.scatter_color.r, lobes.scatter_color.g), lobes.scatter_color.b) > 0.0) {
        float through = lobes.scatter_thickness;
#ifdef HAYLEN_SHADOWS
        if (shadow >= 0) {
            through = max(through, haylen_shadow_thickness(shadow, p));
        }
#endif
        lit += haylen_scatter_through(lobes, n, v, l, through) * (color * fade);
    }
#endif
    return lit;
}

// The cluster of the pixel at the depth, by its tile across the image, counted from the top, and its slice of depth, or -1 past the far distance of the clusters, where no light with a position reaches.
int haylen_find_cluster(float depth) {
    if (depth >= haylen_cluster_slices.z) {
        return -1;
    }

#ifdef HAYLEN_STEREO
    // Both eyes of a pass of two views read the clusters of the group camera that spans them, at the pixel of its image where the point lands.
    vec2 pixel = vec2(haylen_stereo_cluster_x, haylen_stereo_cluster_y) / haylen_stereo_cluster_w;
#else
    vec2 pixel = gl_FragCoord.xy;
#endif
    int column = min(int(pixel.x / haylen_cluster_tiles.x), 15);
    int row = min(int(pixel.y / haylen_cluster_tiles.y), 8);
    int slice = depth <= haylen_cluster_slices.x ? 0 : clamp(int(floor(log(depth / haylen_cluster_slices.x) * haylen_cluster_slices.y)), 0, 23);
    return (slice * 9 + row) * 16 + column;
}

// The place of a light or a decal of the lights of the view that the list of a cluster holds, which follows the 6912 words of the table, which match `kTableWords` of the clusters, with each place in a half of a word, the lower half first.
int haylen_cluster_entry(int place) {
    uint word = haylen_cluster_word(6912 + place / 2);
    return int(((place % 2) == 0 ? word : word >> 16u) & 65535u);
}

#ifndef HAYLEN_TRANSMISSION
// The textures of the decals of the frame, one layer for each, whose base colors hold their color times their alpha and whose colors keep the curve of sRGB. A transmissive surface takes no decals, since the copy of the light of the view takes the slot.
layout(binding=13) uniform texture2DArray haylen_decal_layers;

// What the decals of a point change of a lit surface: its base color in linear light, its metallic share, its roughness, its normal, its occlusion and its emission.
struct HaylenDecalSurface {
    vec3 base_color;
    float metallic;
    float roughness;
    vec3 normal;
    float occlusion;
    vec3 emission;
};

// A texture of a decal at a place of its picture with the change of that place across a pixel, held half a texel of its mip level inside the region of the decal, so the pictures next to it in a sheet never bleed into its edges.
vec4 haylen_decal_texel(float layer, vec2 place, vec2 across, vec2 down, vec4 region) {
    vec2 size = vec2(textureSize(sampler2DArray(haylen_decal_layers, haylen_linear_sampler), 0).xy);
    vec2 spread = max(abs(across), abs(down)) * size;
    vec2 margin = min(vec2(max(max(spread.x, spread.y), 1.0) * 0.5) / size, region.zw * 0.5);
    vec2 held = clamp(place, region.xy + margin, region.xy + region.zw - margin);
    return textureGrad(sampler2DArray(haylen_decal_layers, haylen_linear_sampler), vec3(held, layer - 1.0), across, down);
}

// Two whole numbers of a record of a decal, the first below 256 and the second above it.
vec2 haylen_decal_pair(float packed_pair) {
    float high = floor(packed_pair / 256.0);
    return vec2(packed_pair - high * 256.0, high);
}

// Whether a decal of the layers reaches an instance of the layers, which each come as the lower and the upper 16 of their bits.
bool haylen_decal_reaches(vec2 layers) {
    uvec2 shared_layers = uvec2(layers + 0.5) & uvec2(haylen_draw_receiver.xy + 0.5);
    return (shared_layers.x | shared_layers.y) != 0u;
}

// One decal over a point of the surface. Its record takes the places of two lights: the three rows that take a point of the world into its box, whose sides lie at 0.5 from its middle, its color with the share by which it covers, its emission with the scale of its normals, its region of its textures, the cosine of its largest angle with the scale of its fade and the lower and upper 16 of its layers, and its metallic share and roughness, below 0 for a share that the surface keeps, with the layers of its base color and normal texture in one number and those of its other two in the last one, which adds 65536 for a decal that leaves the base color of the surface.
void haylen_apply_decal(int record, vec3 p, vec3 across, vec3 down, vec3 surface_normal, inout HaylenDecalSurface s) {
    vec4 limits = haylen_light(record + 1, 2);
    vec4 row_z = haylen_light(record, 2);
    vec3 backward = normalize(row_z.xyz);
    float facing = clamp((dot(surface_normal, backward) - limits.x) * limits.y, 0.0, 1.0);
    if (facing <= 0.0 || !haylen_decal_reaches(limits.zw)) {
        return;
    }

    vec4 row_x = haylen_light(record, 0);
    vec4 row_y = haylen_light(record, 1);
    vec4 point = vec4(p, 1.0);
    vec3 local = vec3(dot(row_x, point), dot(row_y, point), dot(row_z, point));
    if (any(greaterThan(abs(local), vec3(0.5)))) {
        return;
    }

    vec4 region = haylen_light(record + 1, 1);
    vec4 flipped = vec4(region.zw, -region.zw);
    vec2 place = region.xy + vec2(local.x + 0.5, 0.5 - local.y) * region.zw;
    vec2 place_across = vec2(dot(row_x.xyz, across), dot(row_y.xyz, across)) * flipped.xw;
    vec2 place_down = vec2(dot(row_x.xyz, down), dot(row_y.xyz, down)) * flipped.xw;

    vec4 color = haylen_light(record, 3);
    vec4 emission = haylen_light(record + 1, 0);
    vec4 shares = haylen_light(record + 1, 3);
    vec2 first_layers = haylen_decal_pair(shares.z);
    bool covers = shares.w < 65536.0;
    vec2 last_layers = haylen_decal_pair(covers ? shares.w : shares.w - 65536.0);
    vec3 base = color.rgb;
    float share = color.a * facing;
    if (first_layers.x > 0.5) {
        vec4 texel = haylen_decal_texel(first_layers.x, place, place_across, place_down, region);
        base *= haylen_decode_srgb(clamp(texel.rgb / max(texel.a, 1.0 / 255.0), 0.0, 1.0));
        share *= texel.a;
    }

    if (share <= 0.0) {
        return;
    }

    float metallic = shares.x;
    float roughness = shares.y;
    float occlusion = 1.0;
    if (last_layers.x > 0.5) {
        vec3 texel = haylen_decal_texel(last_layers.x, place, place_across, place_down, region).rgb;
        occlusion = texel.r;
        roughness *= texel.g;
        metallic *= texel.b;
    }

    vec3 emitted = emission.rgb;
    if (last_layers.y > 0.5) {
        emitted *= haylen_decode_srgb(haylen_decal_texel(last_layers.y, place, place_across, place_down, region).rgb);
    }

    // The picture lies flat on the surface of the mesh, with its width and its height turned into the plane of the surface, so its normals take the place of the ones that the material tilts.
    if (first_layers.y > 0.5) {
        vec2 tilt = haylen_decal_texel(first_layers.y, place, place_across, place_down, region).rg * 2.0 - 1.0;
        float height = sqrt(max(1.0 - dot(tilt, tilt), 0.0));
        vec3 right = normalize(row_x.xyz);
        vec3 up = normalize(row_y.xyz);
        right -= surface_normal * dot(surface_normal, right);
        up -= surface_normal * dot(surface_normal, up);
        vec3 tilted = (right * tilt.x + up * tilt.y) * emission.a + surface_normal * max(height, 1e-3);
        s.normal = normalize(mix(s.normal, normalize(tilted), share));
    }

    if (covers) {
        s.base_color = mix(s.base_color, base, share);
        s.emission *= 1.0 - share;
    }
    s.metallic = metallic < 0.0 ? s.metallic : mix(s.metallic, metallic, share);
    s.roughness = roughness < 0.0 ? s.roughness : mix(s.roughness, roughness, share);
    s.occlusion = mix(s.occlusion, covers ? occlusion : s.occlusion * occlusion, share);
    s.emission += emitted * share;
}

// Lays the decals of the cluster of the point over the surface, in their order, which the list of the cluster keeps after its lights. The change of the point across a pixel comes from the caller, since the lookups of a decal lie past branches that differ between pixels.
void haylen_apply_decals(vec3 p, vec3 across, vec3 down, vec3 surface_normal, inout HaylenDecalSurface s) {
    if (haylen_screen_light.y < 0.5) {
        return;
    }

    int cluster = haylen_find_cluster(dot(haylen_depth_row, vec4(p, 1.0)));
    if (cluster < 0) {
        return;
    }

    int lights = int(haylen_light_counts.x + haylen_light_counts.y + 0.5);
    int first = int(haylen_cluster_word(cluster * 2));
    int count = int(haylen_cluster_word(cluster * 2 + 1));
    int start = count;
    for (int index = 0; index < 256; ++index) {
        if (start <= 0 || haylen_cluster_entry(first + start - 1) < lights) {
            break;
        }

        --start;
    }

    for (int index = 0; index < 256; ++index) {
        if (start + index >= count) {
            break;
        }

        int decal = haylen_cluster_entry(first + start + index) - lights;
        haylen_apply_decal(lights + decal * 2, p, across, down, surface_normal, s);
    }
}
#endif

// The color of an ambient or hemisphere light, which acts as a sky around the surface, seen when looking along a direction: the color of an ambient light from every side, and the color of the side of the sky of a hemisphere light that the direction points to, blended across the horizon.
vec3 haylen_sky_color(int index, vec3 facing) {
    vec4 direction = haylen_light_direction(index);
    vec3 color = haylen_light_color(index).rgb;
    if (int(direction.w + 0.5) == 3) {
        return color;
    }
    return mix(haylen_light_extra(index).rgb, color, 0.5 - 0.5 * dot(facing, direction.xyz));
}

// The light of the surface: the direct light of each light without a position and of each light of the cluster of the pixel, which the shadows of a light that casts them hold back, and the light of the ambient and hemisphere lights, which act as a sky of their colors around the surface, whose diffuse light the occlusion darkens, since it comes from every side, and whose reflection it darkens by the narrower share that a surface reflects the sky from. A hemisphere light reflects the color of the side of its sky that the reflection of the view points to, turned toward the normal as the roughness spreads the reflection. With the layers, the sky also lights the diffuse light that passes from behind, the sheen and the clear coat, whose reflection takes the sky alone, and a stretched highlight reflects the sky along the normal that its stretch bends.
vec3 haylen_light_surface(vec3 n, vec3 v, vec3 p, vec3 surface_normal, vec3 base, float metallic, float roughness, float occlusion, float transmission, float ior, HaylenLayers layers, vec4 baked_light) {
    HaylenLobes lobes = haylen_make_lobes(n, v, base, metallic, roughness, transmission, ior, layers);
    float n_dot_v = max(dot(n, v), 0.0001);
    vec3 facing = n;
#ifdef HAYLEN_LAYERS
    if (lobes.anisotropy > 0.0) {
        vec3 bent_tangent = cross(lobes.across, v);
        vec3 bent_normal = cross(bent_tangent, lobes.across);
        float bend = 1.0 - lobes.anisotropy * (1.0 - roughness);
        bend *= bend;
        facing = normalize(mix(bent_normal, n, bend * bend));
    }
    vec3 coat_reflected = normalize(mix(reflect(-v, lobes.clearcoat_normal), lobes.clearcoat_normal, lobes.clearcoat_alpha));
    vec3 coat_sky = vec3(0.0);
    vec3 behind = vec3(0.0);
    // A retroreflective base reflects the sky back along the view.
    vec3 retro_reflected = normalize(mix(v, facing, lobes.alpha));
    vec3 retro_sky = vec3(0.0);
#endif
    vec3 reflected = normalize(mix(reflect(-v, facing), facing, lobes.alpha));
    vec3 direct = vec3(0.0);
    vec3 ambient = vec3(0.0);
    vec3 sky = vec3(0.0);
    int count = int(haylen_light_counts.x + 0.5);
#ifdef HAYLEN_OCCLUSION
    haylen_screen_shares = haylen_screen_texel(haylen_view_occlusion, ivec2(gl_FragCoord.xy));
#endif

    for (int index = 0; index < 2048; ++index) {
        if (index >= count) {
            break;
        }

        vec4 direction = haylen_light_direction(index);
        vec3 color = haylen_light_color(index).rgb;
        int type = int(direction.w + 0.5);
        if (type == 0) {
            vec3 lit = vec3(1.0);
#ifdef HAYLEN_SHADOWS
            int shadow = int(haylen_light_extra(index).z + 0.5) - 1;
            if (shadow >= 0) {
                lit = haylen_sample_sun_shadow(shadow, p, surface_normal, -direction.xyz);
            }
#endif
#ifdef HAYLEN_OCCLUSION
            lit *= haylen_contact_share(index);
#endif
            lit = mix(vec3(1.0), lit, haylen_light_color(index).a);
#ifdef HAYLEN_LAYERS
            if (lobes.shading == kHaylenShadingShadowOnly) {
                haylen_gather_shadow(dot(n, -direction.xyz), color, 1.0, lit);
                continue;
            }
#endif
            direct += haylen_direct_light(lobes, n, v, -direction.xyz, color, lit);
#ifdef HAYLEN_LAYERS
            if (dot(n, direction.xyz) > 0.0 && max(max(lobes.scatter_color.r, lobes.scatter_color.g), lobes.scatter_color.b) > 0.0) {
                float through = lobes.scatter_thickness;
#ifdef HAYLEN_SHADOWS
                if (shadow >= 0) {
                    through = max(through, haylen_sun_shadow_thickness(shadow, p));
                }
#endif
                direct += haylen_scatter_through(lobes, n, v, -direction.xyz, through) * color;
            }
#endif
        } else {
            ambient += haylen_sky_color(index, n);
#ifndef HAYLEN_SIMPLE
            sky += haylen_sky_color(index, reflected);
#endif
#ifdef HAYLEN_LAYERS
            coat_sky += haylen_sky_color(index, coat_reflected);
            behind += haylen_sky_color(index, -n);
            if (lobes.retroreflection > 0.0) {
                retro_sky += haylen_sky_color(index, retro_reflected);
            }
#endif
        }
    }

    int cluster = haylen_find_cluster(dot(haylen_depth_row, vec4(p, 1.0)));
    if (cluster >= 0) {
        int first = int(haylen_cluster_word(cluster * 2));
        int lights = int(haylen_cluster_word(cluster * 2 + 1));
        int known = int(haylen_light_counts.x + haylen_light_counts.y + 0.5);
        for (int index = 0; index < 2048; ++index) {
            if (index >= lights) {
                break;
            }

            // The decals of the cluster follow its lights in the list.
            int light = haylen_cluster_entry(first + index);
            if (light >= known) {
                break;
            }

            if (int(haylen_light_direction(light).w + 0.5) == 5) {
                direct += haylen_light_rectangle(light, lobes, n, v, p);
            } else {
                direct += haylen_light_point(light, lobes, n, v, p, surface_normal);
            }
        }
    }

    // The environment adds the illuminance of its ambient light and the light of its sky along the reflection, filtered at the roughness of the reflection, which the accumulation of the sky keeps as the illuminance of a sky of that radiance.
    if (haylen_environment.x > 0.0 || haylen_environment.z > 0.0) {
        ambient += haylen_environment_irradiance(n);
#ifndef HAYLEN_SIMPLE
        sky += haylen_environment_light(reflected, roughness) * kHaylenPi;
#endif
#ifdef HAYLEN_LAYERS
        coat_sky += haylen_environment_light(coat_reflected, layers.clearcoat_roughness) * kHaylenPi;
        behind += haylen_environment_irradiance(-n);
        if (lobes.retroreflection > 0.0) {
            retro_sky += haylen_environment_light(retro_reflected, roughness) * kHaylenPi;
        }
#endif
    }

#ifdef HAYLEN_OCCLUSION
    occlusion *= mix(1.0, haylen_screen_shares.r, haylen_screen_light.x);
#endif
    // A sky that gives a surface facing it the illuminance E has the radiance E / pi in every direction. The light that a light map baked takes the place of the light of the sky by its share.
    ambient = mix(ambient, baked_light.rgb, baked_light.a);
    vec3 diffuse_light = ambient * occlusion;
#ifdef HAYLEN_LAYERS
    // The light of the sky reaches the shadows of the lights too, so it lightens them, and the occlusion of the screen darkens it.
    if (lobes.shading == kHaylenShadingShadowOnly) {
        haylen_shadow_light += vec2(dot(ambient, kHaylenShadowWeights), dot(diffuse_light, kHaylenShadowWeights));
        return vec3(0.0);
    }
#endif
#ifdef HAYLEN_SIMPLE
    // A simple surface takes the light from every side by its diffuse share alone, with the indirect light that the screen found.
#ifdef HAYLEN_OCCLUSION
    vec4 gathered = haylen_screen_texel(haylen_view_indirect, min(ivec2(gl_FragCoord.xy), haylen_screen_last(haylen_view_indirect)));
    diffuse_light = diffuse_light * (1.0 - gathered.a) + gathered.rgb;
#endif
    return direct + lobes.diffuse_color / kHaylenPi * diffuse_light;
#else
    vec3 mirrored = sky / kHaylenPi * haylen_occlude_reflection(n_dot_v, roughness, occlusion);

    // A normal that a normal texture tilts reflects some directions from under the surface of the mesh, where no light of the sky comes from, so the reflection fades as it dips under the horizon of the mesh.
    float horizon = clamp(1.0 + dot(reflected, surface_normal), 0.0, 1.0);
    mirrored *= horizon * horizon;
#ifdef HAYLEN_OCCLUSION
    // The indirect light of the screen adds the light it found and keeps the light of the sky for the share of its rays that found nothing, and the reflections of the screen replace the reflection of the sky by the share they found. An image of one texel gives its texel to every pixel.
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec4 bounced = haylen_screen_texel(haylen_view_indirect, min(pixel, haylen_screen_last(haylen_view_indirect)));
    vec4 found = haylen_screen_texel(haylen_view_reflections, min(pixel, haylen_screen_last(haylen_view_reflections)));
    diffuse_light = diffuse_light * (1.0 - bounced.a) + bounced.rgb;
    mirrored = mirrored * (1.0 - found.a) + found.rgb;
#endif
    // The light of the sky that the reflection takes leaves the diffuse light the rest.
    vec3 f0 = lobes.f0;
#ifndef HAYLEN_LAYERS
    vec3 reflected_share = f0 * lobes.sky_share.x + lobes.f90 * lobes.sky_share.y;
    return direct + lobes.diffuse_color / kHaylenPi * diffuse_light * (1.0 - reflected_share) + mirrored * reflected_share * lobes.energy;
#else
    // The retroreflection takes the share of its base from the sky back along the view, which the reflections of the screen never find.
    if (lobes.retroreflection > 0.0) {
        float retro_horizon = clamp(1.0 + dot(retro_reflected, surface_normal), 0.0, 1.0);
        vec3 retro_mirrored = retro_sky / kHaylenPi * haylen_occlude_reflection(n_dot_v, roughness, occlusion) * (retro_horizon * retro_horizon);
        mirrored = mix(mirrored, retro_mirrored, lobes.retroreflection);
    }
    f0 = mix(f0, lobes.film, lobes.iridescence);
    vec3 reflected_share = f0 * lobes.sky_share.x + lobes.f90 * lobes.sky_share.y;
    vec3 scattered = (lobes.diffuse_color + lobes.scatter_color) / kHaylenPi * diffuse_light * (1.0 - reflected_share);
    vec3 sky_through = lobes.scatter_color * exp(-lobes.scatter_thickness / lobes.scatter_radius) / kHaylenPi * behind * occlusion;
    vec3 under = scattered + sky_through + lobes.transmitted_color / kHaylenPi * behind * occlusion + mirrored * reflected_share * lobes.energy;
    under = under * lobes.sheen_cover + lobes.sheen_color * lobes.sheen_share / kHaylenPi * diffuse_light;
    float coat_n_dot_v = max(dot(lobes.clearcoat_normal, v), 0.0001);
    vec2 coat_share = haylen_reflect_sky(coat_n_dot_v, layers.clearcoat_roughness);
    float coat_horizon = clamp(1.0 + dot(coat_reflected, surface_normal), 0.0, 1.0);
    vec3 coat = coat_sky / kHaylenPi * haylen_occlude_reflection(coat_n_dot_v, layers.clearcoat_roughness, occlusion) * (coat_horizon * coat_horizon * layers.clearcoat * (0.04 * coat_share.x + coat_share.y));
    return direct + under * lobes.clearcoat_cover + coat;
#endif
#endif
}
#endif

#ifdef HAYLEN_TRANSMISSION
// The share of the half size of the view, from its edges inward, over which the light behind a transmissive surface turns from the copy of the light of the view to the light of the sky, so what bends out of the view never ends at a hard line.
const float kHaylenTransmissionEdge = 0.1;

// The light of the sky that comes from a direction, the radiance E / pi of the ambient and hemisphere lights of the view with the sharp sky of its environment, which shows behind a transmissive surface where its light comes from outside the view.
vec3 haylen_sky_light(vec3 direction) {
    vec3 sky = vec3(0.0);
    int count = int(haylen_light_counts.x + 0.5);
    for (int index = 0; index < 2048; ++index) {
        if (index >= count) {
            break;
        }

        if (int(haylen_light_direction(index).w + 0.5) != 0) {
            sky += haylen_sky_color(index, direction);
        }
    }
    return sky / kHaylenPi + haylen_environment_light(direction, 0.0);
}

// Where the light that leaves the volume of a transmissive surface meets the scene, as a point, or as a direction with a w of 0: on the plane that faces the camera at the distance whose reciprocal the scene gives, inside the volume where the scene lies closer than the point where the light leaves, as the floor of a pool does, and along the light where nothing lies or the light runs away from the plane. The distance that the light crossed inside the volume comes back in `crossed`.
vec4 haylen_transmission_hit(vec3 p, vec3 inside, float chord, vec3 exit_point, vec3 leaving, float scene_inverse, out float crossed) {
    float exit_depth = dot(haylen_transmission_depth_row, vec4(exit_point, 1.0));
    if (exit_depth * scene_inverse > 1.0) {
        float entry_depth = dot(haylen_transmission_depth_row, vec4(p, 1.0));
        float inside_along = max(dot(haylen_transmission_depth_row.xyz, inside), 1e-4);
        crossed = clamp((1.0 - entry_depth * scene_inverse) / (inside_along * scene_inverse), 0.0, chord);
        return vec4(p + inside * crossed, 1.0);
    }

    crossed = chord;
    float along = dot(haylen_transmission_depth_row.xyz, leaving) * scene_inverse;
    if (along <= 0.0) {
        return vec4(leaving, 0.0);
    }
    return vec4(exit_point * along + leaving * (1.0 - exit_depth * scene_inverse), along);
}

// The point of the copy of the light of the view, from 0 to 1, where a point or a direction of the world shows, with the share of the copy it takes in its third number: 1 inside the view, fading to 0 at its edges and behind the camera.
vec3 haylen_transmission_place(vec4 hit) {
    vec4 clip = haylen_transmission_view_projection * hit;
    vec2 device = clip.xy / max(clip.w, 1e-6);
    device.y = -device.y;
    float inside_view = clamp((1.0 - max(abs(device.x), abs(device.y))) / kHaylenTransmissionEdge, 0.0, 1.0);
    return vec3(device * 0.5 + 0.5, clip.w > 0.0 ? inside_view : 0.0);
}

// 1 over the distance of the opaque scene at a point of the view, from 0 to 1, blended between the four pixels of the depth of the G-buffer around it. On a flat surface 1 over the distance changes linearly across the screen, so the blend follows a floor or a wall seen at any angle without steps.
float haylen_transmission_scene(vec2 place, vec4 depth_numbers) {
    vec2 texel = place * haylen_transmission_pixels.xy - 0.5;
    vec2 corner = floor(texel);
    vec2 weight = texel - corner;
    ivec2 last = ivec2(haylen_transmission_pixels.xy) - 1;
    ivec2 first = clamp(ivec2(corner), ivec2(0), last);
    ivec2 second = clamp(ivec2(corner) + 1, ivec2(0), last);
    float top_left = haylen_scene_inverse_distance(haylen_view_depth_texel(haylen_nearest_sampler, first), depth_numbers);
    float top_right = haylen_scene_inverse_distance(haylen_view_depth_texel(haylen_nearest_sampler, ivec2(second.x, first.y)), depth_numbers);
    float bottom_left = haylen_scene_inverse_distance(haylen_view_depth_texel(haylen_nearest_sampler, ivec2(first.x, second.y)), depth_numbers);
    float bottom_right = haylen_scene_inverse_distance(haylen_view_depth_texel(haylen_nearest_sampler, second), depth_numbers);
    return mix(mix(top_left, top_right, weight.x), mix(bottom_left, bottom_right, weight.x), weight.y);
}

// Where the ray of the view that bends into the surface by an index of refraction and crosses its volume shows in the copy of the light of the view, with the first guess of that place, the direction in which the light leaves the volume and the distance it crossed inside it.
vec3 haylen_transmission_target(vec3 n, vec3 v, vec3 p, float ior, int refraction, float thickness, float scene, vec4 depth_numbers, out vec3 guess, out vec3 leaving, out float crossed) {
    vec3 inside = refract(-v, n, 1.0 / ior);
    float entering = max(-dot(n, inside), 1e-4);
    float chord = 0.0;
    leaving = -v;
    if (thickness > 0.0 && refraction == kHaylenRefractionSphere) {
        // Where the rounding of a grazing ray would leave no light, the light leaves along the sphere, the limit of the exact ray.
        chord = thickness * entering;
        vec3 exit_normal = normalize(inside * chord + n * (thickness * 0.5));
        float cosine = dot(inside, exit_normal);
        float k = max(1.0 - ior * ior * (1.0 - cosine * cosine), 0.0);
        leaving = normalize(ior * inside + (sqrt(k) - ior * cosine) * exit_normal);
    } else if (thickness > 0.0 && refraction == kHaylenRefractionPlanar) {
        chord = thickness / entering;
    }
    vec3 exit_point = p + inside * chord;
    guess = haylen_transmission_place(haylen_transmission_hit(p, inside, chord, exit_point, leaving, scene, crossed));
    float reached_scene = haylen_transmission_scene(guess.xy, depth_numbers);
    return haylen_transmission_place(haylen_transmission_hit(p, inside, chord, exit_point, leaving, reached_scene, crossed));
}

// The light that reaches a place of the copy of the light of the view at a mip level, or the light of the sky along the direction the light leaves in, where the place lies outside the view.
vec3 haylen_transmission_light(vec3 place, vec3 leaving, float level) {
    vec3 copied = haylen_view_copy_lod(place.xy, level).rgb;
    if (haylen_light_counts.z > 0.5) {
        copied = haylen_expand_light(copied);
    }
    return mix(haylen_sky_light(leaving), copied / haylen_eye.w, place.z);
}

// The light behind a transmissive surface that passes through it. The ray of the view bends into the surface by the index of refraction and crosses the volume that the refraction describes, as thick as the thickness: a thin wall lets it through as it came, a sphere tangent to the surface at the point bends it out again where it leaves, as far from the center as it came in, so it never reflects inside, and a slab lets it out parallel to how it came in. The light that leaves meets the scene on the plane of the opaque surface behind the pixel, which the depth of the G-buffer holds, and once more on the plane of the surface it reached there, and the copy of the light of the view shows what lies at that point, or the light of the sky where the point lies outside the view. The copy blurs by the roughness of the material as the index of refraction spreads it, and by how far the first guess moves across the pixel, so a view that the volume shrinks never sparkles. A dispersion above 0 bends the red and the blue light by indices of refraction spread around the index of the surface, as the Abbe number of glTF describes, so the edges of what lies behind split into their colors. The light takes the base color, the attenuation color over the distance it crossed, and the share that the surface does not reflect.
vec3 haylen_transmit_light(vec3 n, vec3 v, vec3 p, vec3 base, float metallic, float roughness, float transmission, float ior, float dispersion, int refraction, float thickness, vec3 attenuation_color, float attenuation, vec4 depth_numbers) {
    float scene = haylen_scene_inverse_distance(haylen_view_depth_texel(haylen_nearest_sampler, ivec2(gl_FragCoord.xy)), depth_numbers);
    vec3 guess = vec3(0.0);
    vec3 leaving = vec3(0.0);
    float crossed = 0.0;
    vec3 place = haylen_transmission_target(n, v, p, ior, refraction, thickness, scene, depth_numbers, guess, leaving, crossed);

    vec2 guess_texels = guess.xy * haylen_transmission_pixels.xy;
    float footprint = max(length(dFdx(guess_texels)), length(dFdy(guess_texels)));
    float spread = roughness * clamp(ior * 2.0 - 2.0, 0.0, 1.0);
    float level = min(max(log2(max(haylen_transmission_pixels.x, haylen_transmission_pixels.y)) * spread, log2(max(footprint, 1.0))), haylen_transmission_pixels.w - 1.0);
    vec3 behind = haylen_transmission_light(place, leaving, level);

    // A dispersive volume bends red less and blue more than the index of refraction, by a spread that its Abbe number sets, so the light behind it splits into its colors at the edges.
    if (dispersion > 0.0) {
        float half_spread = (ior - 1.0) * 0.025 * dispersion;
        vec3 red_guess = vec3(0.0);
        vec3 red_leaving = vec3(0.0);
        float red_crossed = 0.0;
        vec3 red = haylen_transmission_target(n, v, p, ior - half_spread, refraction, thickness, scene, depth_numbers, red_guess, red_leaving, red_crossed);
        vec3 blue_guess = vec3(0.0);
        vec3 blue_leaving = vec3(0.0);
        float blue_crossed = 0.0;
        vec3 blue = haylen_transmission_target(n, v, p, ior + half_spread, refraction, thickness, scene, depth_numbers, blue_guess, blue_leaving, blue_crossed);
        behind.r = haylen_transmission_light(red, red_leaving, level).r;
        behind.b = haylen_transmission_light(blue, blue_leaving, level).b;
    }

    vec3 tint = attenuation > 0.0 ? pow(attenuation_color, vec3(crossed * attenuation)) : vec3(1.0);
    float reflectance = (ior - 1.0) / (ior + 1.0);
    float f0 = reflectance * reflectance;
    float fresnel = f0 + (1.0 - f0) * pow(1.0 - clamp(dot(n, v), 0.0, 1.0), 5.0);
    return behind * base * tint * (transmission * (1.0 - metallic) * (1.0 - fresnel));
}
#endif
@end
