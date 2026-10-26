// Draws the lights of a lit canvas as instances of one quad, each with its values as attributes that stay the same across its quad. The program compiles as `light`, and as `light_shadowed` with `HAYLEN_SHADOWS` for the lights that cast shadows, since a modest GPU reads the shadow map that a branch guards even for a light without shadows. Both also compile with `HAYLEN_UNIFORM_LIGHTING`, as `light_uniform` and `light_uniform_shadowed`, for a canvas whose draws all take the lights as its background does, which has no images of the light mask, layer and surface of each pixel to read.
@feature uniform HAYLEN_UNIFORM_LIGHTING
@feature shadowed HAYLEN_SHADOWS

@vs light_vs
layout(binding=0) uniform light_vs_params {
    mat4 view_projection;
};

in vec2 corner;
// Area: xy is the center of the quad and zw its half size, turned by the rotation in w of the origin.
in vec4 instance_area;
in vec4 instance_color;
in vec4 instance_shape;
in vec4 instance_cone;
in vec4 instance_origin;
in vec4 instance_range;
in vec4 instance_shadow_color;
in vec4 instance_shadow_map;
in vec4 instance_shadow_axis;
out vec2 world;
out vec2 shape_uv;
flat out vec4 color;
flat out vec4 shape;
flat out vec4 cone;
flat out vec4 origin;
flat out vec4 range;
flat out vec4 shadow_color;
flat out vec4 shadow_map;
flat out vec4 shadow_axis;

void main() {
    vec2 local = (corner * 2.0 - 1.0) * instance_area.zw;
    float sine = sin(instance_origin.w);
    float cosine = cos(instance_origin.w);
    world = instance_area.xy + vec2(local.x * cosine - local.y * sine, local.x * sine + local.y * cosine);
    shape_uv = corner;
    color = instance_color;
    shape = instance_shape;
    cone = instance_cone;
    origin = instance_origin;
    range = instance_range;
    shadow_color = instance_shadow_color;
    shadow_map = instance_shadow_map;
    shadow_axis = instance_shadow_axis;
    gl_Position = view_projection * vec4(world, 0.0, 1.0);
}
@end

@fs light_fs
in vec2 world;
in vec2 shape_uv;
// Color: rgb is the light color times its intensity and a the blend mode, 0 to add, 1 to subtract, 2 to mix and 3 to keep the maximum.
flat in vec4 color;
// Shape: x is the kind, 0 for point, 1 for spot and 2 for directional lights, y the radius, z the height and w the shadow row, or -1 without shadows.
flat in vec4 shape;
// Cone: xy is the direction and zw the cosines of half the inner and half the outer angle.
flat in vec4 cone;
// Origin: xy is the light position and z the item mask.
flat in vec4 origin;
// Range: xy is the lowest and highest layer and z the width in texels of the window the shadow filter reads.
flat in vec4 range;
flat in vec4 shadow_color;
// Shadow map: x is the width in texels of its base row and y the depth bias.
flat in vec4 shadow_map;
// Shadow axis of directional lights: x and y place the first texel and the span across the light, z and w the start and span of depths along it.
flat in vec4 shadow_axis;
layout(binding=0) uniform texture2D shape_texture;
#ifndef HAYLEN_UNIFORM_LIGHTING
layout(binding=1) uniform texture2D surface_texture;
layout(binding=2) uniform texture2D info_texture;
#endif
layout(binding=3) uniform texture2D shadow_texture;
layout(binding=0) uniform sampler shape_sampler;
#ifndef HAYLEN_UNIFORM_LIGHTING
layout(binding=1) uniform sampler surface_sampler;
#endif
layout(binding=2) uniform sampler shadow_sampler;
@sample_type shadow_texture unfilterable_float
@sampler_type shadow_sampler nonfiltering

out vec4 frag_color;

const float PI = 3.14159265;

#ifdef HAYLEN_SHADOWS
// The 1D shadow map of point and spot lights stores the nearest occluder of each direction around the light, and the map of directional lights the nearest occluder along the light at each point across it, both as a fraction of their range. After the base row come smaller copies, each half as wide as the one before, whose texels keep the nearest occluder of the two texels they cover.
// The shadow is the share of a window centered on the point that lies behind its occluders, where every texel counts by how much of it the window covers, so the edge moves smoothly with the point instead of in steps of whole texels. The window is as wide as the filter and never narrower than the texels one pixel spans, and the smallest copy that still gives it at most 16 texels carries it, so a wide soft edge costs as little as a sharp one.
float shadow_amount(vec2 offset, float reach_distance, float pixel) {
    float width = shadow_map.x;
    bool directional = shape.x > 1.5;
    float coordinate;
    float depth;
    float footprint;
    if (directional) {
        vec2 across = vec2(-cone.y, cone.x);
        coordinate = (dot(world, across) - shadow_axis.x) / shadow_axis.y * width;
        depth = (dot(world, cone.xy) - shadow_axis.z) / shadow_axis.w;
        footprint = pixel / shadow_axis.y * width;
    } else {
        coordinate = (atan(offset.y, offset.x) / (2.0 * PI) + 0.5) * width;
        depth = reach_distance / shape.y;
        footprint = pixel / max(reach_distance, 0.0001) / (2.0 * PI) * width;
    }

    float window = min(max(range.z, footprint), width);
    float scale = exp2(clamp(ceil(log2(window / 16.0)), 0.0, 6.0));
    float texels = width / scale;
    float start = 2.0 * (width - texels);
    float low = (coordinate - 0.5 * window) / scale;
    float high = (coordinate + 0.5 * window) / scale;
    float blocked = 0.0;
    for (int tap = 0; tap < 18; tap++) {
        float cell = floor(low) + float(tap);
        if (cell >= high) {
            break;
        }
        float cover = min(cell + 1.0, high) - max(cell, low);
        float texel = directional ? clamp(cell, 0.0, texels - 1.0) : mod(cell, texels);
        float occluder = texelFetch(sampler2D(shadow_texture, shadow_sampler), ivec2(int(start + texel), int(shape.w)), 0).x;
        blocked += depth > occluder + shadow_map.y ? cover : 0.0;
    }
    return blocked / (high - low);
}
#endif

void main() {
#ifdef HAYLEN_SHADOWS
    // The size of a pixel in the world, taken before any branch, where the derivatives of every pixel are still known.
    float world_pixel = 0.5 * (length(dFdx(world)) + length(dFdy(world)));
#endif
#ifndef HAYLEN_UNIFORM_LIGHTING
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec4 info = texelFetch(sampler2D(info_texture, surface_sampler), pixel, 0);
    int mask = int(info.x * 255.0 + 0.5);
    float layer = floor(info.y * 255.0 + 0.5) - 128.0;
    if ((mask & int(origin.z)) == 0 || layer < range.x || layer > range.y) {
        discard;
    }
#endif

    float kind = shape.x;
    vec2 offset = world - origin.xy;
    float along = length(offset);
    vec4 shaped = kind > 1.5 ? vec4(1.0) : texture(sampler2D(shape_texture, shape_sampler), shape_uv);
    float falloff = shaped.a;
    if (kind > 0.5 && kind < 1.5) {
        falloff *= smoothstep(cone.w, cone.z, dot(offset / max(along, 0.0001), cone.xy));
    }

    // Normal-mapped pixels have a shininess and receive light by the angle it reaches them at, with a highlight toward the viewer.
    float diffuse = 1.0;
    float specular = 0.0;
#ifndef HAYLEN_UNIFORM_LIGHTING
    float shininess = info.z * 255.0;
    if (shininess > 0.5) {
        vec4 surface = texelFetch(sampler2D(surface_texture, surface_sampler), pixel, 0);
        vec2 planar = surface.xy * 2.0 - 1.0;
        vec3 normal = vec3(planar, sqrt(max(0.0, 1.0 - dot(planar, planar))));
        // A light at the height of the surface right on the pixel shines straight at it, instead of from no direction.
        vec3 toward = kind > 1.5 ? vec3(-cone.xy, shape.z) : vec3(-offset, shape.z);
        toward = length(toward) > 0.0001 ? normalize(toward) : vec3(0.0, 0.0, 1.0);
        diffuse = max(dot(normal, toward), 0.0);
        specular = surface.z * pow(max(dot(normal, normalize(toward + vec3(0.0, 0.0, 1.0))), 0.0), shininess);
    }
#endif

#ifdef HAYLEN_SHADOWS
    float shadowed = shadow_amount(offset, along, world_pixel) * shadow_color.a;
#else
    float shadowed = 0.0;
#endif
    vec3 tint = color.rgb * shaped.rgb;
    if (color.a > 1.5 && color.a < 2.5) {
        frag_color = vec4(tint, clamp(falloff * (diffuse + specular) * (1.0 - shadowed), 0.0, 1.0));
        return;
    }
    vec3 lit = tint * falloff * (diffuse + specular);
    frag_color = vec4(mix(lit, shadow_color.rgb * falloff, shadowed), 1.0);
}
@end

@program light light_vs light_fs
@variants light [uniform] [shadowed]
