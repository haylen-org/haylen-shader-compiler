// The surface of an impostor that holds views of a model from every side, on the surface contract of `haylen/3d/surface3d.glsl`: a quad that faces whoever sees it, the camera or the light of a shadow, and shows the three baked views around that direction, each moved to where the ray of the pixel meets the surface that the view saw. The views lie in a square grid over an octahedron, or over its upper half, each with the colors, the normals, the depths, the roughness and the metallic share of the model, so a far model keeps its light, its shadows and its place among the surfaces around it. The command `haylen app bake impostors` writes the images, and a model file names them in the extension `HAYLEN_impostor`.
@include haylen/3d/surface3d.glsl

@block octahedral3d_views
// The direction from the middle of the model toward the eye of a view, from the place of the view on the square of the octahedron, from -1 to 1.
vec3 octahedral_direction(vec2 place, bool hemisphere) {
    if (hemisphere) {
        vec2 turned = vec2(place.x + place.y, place.x - place.y) * 0.5;
        return normalize(vec3(turned.x, 1.0 - abs(turned.x) - abs(turned.y), turned.y));
    }

    float height = 1.0 - abs(place.x) - abs(place.y);
    vec2 side = vec2(place.x < 0.0 ? -1.0 : 1.0, place.y < 0.0 ? -1.0 : 1.0);
    vec2 folded = height < 0.0 ? (1.0 - abs(place.yx)) * side : place;
    return normalize(vec3(folded.x, height, folded.y));
}

// The direction along the width of a view, and one of its own for the views from straight above and below.
vec3 octahedral_right(vec3 direction) {
    vec2 level = vec2(direction.z, -direction.x);
    float size = length(level);
    return size > 1e-4 ? vec3(level.x / size, 0.0, level.y / size) : vec3(1.0, 0.0, 0.0);
}
@end

@block surface_vertex
@include_block octahedral3d_views

// The middle of the model in the space of its mesh with the radius of the sphere that holds it, and the count of the views on each side of the grid with 1 in the second number for views of the upper half alone.
layout(binding=1) uniform octahedral3d_shape {
    vec4 octahedral_sphere;
    vec4 octahedral_grid;
};

// The place of a direction on the square of the octahedron, from -1 to 1, which `octahedral_direction` turns back.
vec2 octahedral_place(vec3 direction, bool hemisphere) {
    vec3 spread = hemisphere ? vec3(direction.x, max(direction.y, 0.0), direction.z) : direction;
    vec2 place = spread.xz / max(abs(spread.x) + abs(spread.y) + abs(spread.z), 1e-6);
    if (hemisphere) {
        return vec2(place.x + place.y, place.x - place.y);
    }

    vec2 side = vec2(place.x < 0.0 ? -1.0 : 1.0, place.y < 0.0 ? -1.0 : 1.0);
    return spread.y < 0.0 ? (1.0 - abs(place.yx)) * side : place;
}

// The line from a point of the world toward the eye of the pass in its first three numbers, whose fourth divides the line into the distance to that eye and is 0 for a pass of parallel rays.
vec4 octahedral_line(HaylenVertex v, vec3 point) {
#ifdef HAYLEN_CASTER
    // The eye of a caster is the light of its shadow, the one point that the matrix of the pass takes to no place of the image, which holds for a shadow flattened onto a plane too.
    mat4 rows = transpose(haylen_view_projection);
    vec3 numbers = rows[0].w * cross(rows[1].xyz, rows[3].xyz) + rows[1].w * cross(rows[3].xyz, rows[0].xyz) + rows[3].w * cross(rows[0].xyz, rows[1].xyz);
    float volume = dot(rows[0].xyz, cross(rows[1].xyz, rows[3].xyz));
    return vec4(numbers + volume * point, abs(volume));
#else
    vec3 along = transpose(haylen_view_projection)[3].xyz;
    return dot(along, along) > 0.0 ? vec4(v.eye - point, 1.0) : vec4(-haylen_view_depth_row.xyz, 0.0);
#endif
}

// The quaternion of a rotation.
vec4 octahedral_quaternion(mat3 turn) {
    vec4 squares = vec4(turn[0].x - turn[1].y - turn[2].z, turn[1].y - turn[0].x - turn[2].z, turn[2].z - turn[0].x - turn[1].y, turn[0].x + turn[1].y + turn[2].z) + 1.0;
    vec3 sums = vec3(turn[1].z + turn[2].y, turn[2].x + turn[0].z, turn[0].y + turn[1].x);
    vec3 differences = vec3(turn[1].z - turn[2].y, turn[2].x - turn[0].z, turn[0].y - turn[1].x);
    vec4 found = vec4(differences, squares.w);
    if (squares.w < 1.0) {
        if (squares.x >= squares.y && squares.x >= squares.z) {
            found = vec4(squares.x, sums.z, sums.y, differences.x);
        } else if (squares.y >= squares.z) {
            found = vec4(sums.z, squares.y, sums.x, differences.y);
        } else {
            found = vec4(sums.y, sums.x, squares.z, differences.z);
        }
    }
    return normalize(found);
}

void haylen_vertex(inout HaylenVertex v) {
    vec3 center = (v.model * vec4(octahedral_sphere.xyz, 1.0)).xyz;
    vec4 line = octahedral_line(v, center);
    mat3 axes = mat3(v.model);
    float volume = max(abs(determinant(axes)), 1e-30);
    vec3 inside = transpose(v.normal_matrix) * line.xyz / volume;
    float reach = max(length(inside), 1e-30);
    vec3 toward = inside / reach;

    // The quad stands across the line to the eye and covers the sphere as that eye sees it, a little wider from near.
    float nearness = min(octahedral_sphere.w * line.w / reach, 0.95);
    float size = 1.0 / sqrt(1.0 - nearness * nearness);
    vec3 right = octahedral_right(toward);
    vec3 up = cross(toward, right);
    vec2 corner = vec2(v.uv.x * 2.0 - 1.0, 1.0 - v.uv.y * 2.0) * size;
    vec3 place = right * corner.x + up * corner.y;
    v.world_position = center + axes * (place * octahedral_sphere.w);
    v.world_normal = normalize(line.xyz);

    // The fragment stage takes the ray of its pixel back into the space of the mesh by the turn of the copy and the scales of its axes over that of the last, with a mirrored copy turned over along the first.
    vec3 scales = max(vec3(length(axes[0]), length(axes[1]), length(axes[2])), vec3(1e-15));
    float side = determinant(axes) < 0.0 ? -1.0 : 1.0;
    vec3 forward = axes[2] / scales.z;
    vec3 above = normalize(axes[1] - forward * dot(axes[1], forward));
    v.custom1 = octahedral_quaternion(mat3(cross(above, forward), above, forward));
    float views = octahedral_grid.x;
    vec2 cell = (octahedral_place(toward, octahedral_grid.y > 0.5) * 0.5 + 0.5) * (views - 1.0);
    v.custom0 = vec4(cell, side * scales.x / scales.z, scales.y / scales.z);
    v.uv = place.xy;
    v.uv1 = vec2(place.z, octahedral_sphere.w * scales.z);
}
@end

@block surface_fragment
@include_block octahedral3d_views

// The material of the impostor: the color in linear light that multiplies its colors, the light it gives off, its metallic share and roughness that multiply those of its images, and the count of the views on each side of the grid with 1 in the second number for views of the upper half alone, and in the third and the fourth for colors and emissive colors that the sampler does not decode.
layout(binding=6) uniform octahedral3d_material {
    vec4 octahedral_color;
    vec4 octahedral_emission;
    vec4 octahedral_surface;
    vec4 octahedral_views;
};

layout(binding=0) uniform texture2D octahedral_colors;
layout(binding=0) uniform sampler octahedral_colors_sampler;
layout(binding=1) uniform texture2D octahedral_normals;
layout(binding=1) uniform sampler octahedral_normals_sampler;
layout(binding=2) uniform texture2D octahedral_surfaces;
layout(binding=2) uniform sampler octahedral_surfaces_sampler;
layout(binding=3) uniform texture2D octahedral_emissions;
layout(binding=3) uniform sampler octahedral_emissions_sampler;

// The slope of a ray against a view that sees the surface from the side, which bounds how far the depth of the view moves a point.
const float kOctahedralSlope = 0.2;

vec3 octahedral_turn(vec4 quaternion, vec3 vector) {
    vec3 across = 2.0 * cross(quaternion.xyz, vector);
    return vector + quaternion.w * across + cross(quaternion.xyz, across);
}

// The place of a point of the model in the image of a view, which holds the views in rows from the top.
vec2 octahedral_read(vec3 point, vec2 view, vec3 right, vec3 up) {
    vec2 place = clamp(vec2(0.5 + 0.5 * dot(point, right), 0.5 - 0.5 * dot(point, up)), 0.002, 0.998);
    return (view + place) / octahedral_views.x;
}

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    vec4 back = vec4(-f.custom1.xyz, f.custom1.w);
    vec3 ratios = vec3(f.custom0.zw, 1.0);
    vec3 start = vec3(f.uv, f.uv1.x);
    vec3 ray = octahedral_turn(back, f.ray_direction) / ratios;
    bool hemisphere = octahedral_views.y > 0.5;

    // The three views around the direction to the eye, the corners of the half of the cell of the grid that the direction lies in, each with its share, and 1 for the two shares together at every place.
    float last = octahedral_views.x - 1.0;
    vec2 cell = clamp(floor(f.custom0.xy), vec2(0.0), vec2(last - 1.0));
    vec2 inside = clamp(f.custom0.xy - cell, 0.0, 1.0);
    vec2 views[3];
    views[0] = cell;
    views[1] = cell + vec2(1.0);
    views[2] = cell + (inside.x > inside.y ? vec2(1.0, 0.0) : vec2(0.0, 1.0));
    float shares[3];
    shares[0] = min(1.0 - inside.x, 1.0 - inside.y);
    shares[1] = min(inside.x, inside.y);
    shares[2] = abs(inside.x - inside.y);

    // The mip level follows the size of a pixel on the quad, up to the level where a view still spans four texels, so no view takes the colors of the views beside it.
    vec3 across = dFdx(start);
    vec3 down = dFdy(start);
    float texels = 0.5 * max(length(across), length(down));
    float bound = min(1.0, 0.25 / max(texels, 1e-6)) * 0.5 / octahedral_views.x;

    vec4 color = vec4(0.0);
    vec4 shape = vec4(0.0);
    float heaviest = -1.0;
    vec2 surface_place = vec2(0.0);
    vec2 surface_right = vec2(0.0);
    vec2 surface_down = vec2(0.0);
    for (int index = 0; index < 3; ++index) {
        vec3 toward = octahedral_direction(views[index] / last * 2.0 - 1.0, hemisphere);
        vec3 right = octahedral_right(toward);
        vec3 up = cross(toward, right);
        float slope = min(dot(ray, toward), -kOctahedralSlope * length(ray));
        vec2 right_step = vec2(dot(across, right), -dot(across, up)) * bound;
        vec2 down_step = vec2(dot(down, right), -dot(down, up)) * bound;

        // The depth that the view holds where the ray crosses its middle moves the point along the ray to the surface that the view saw.
        float middle = -dot(start, toward) / slope;
        vec2 first = octahedral_read(start + ray * middle, views[index], right, up);
        float height = textureGrad(sampler2D(octahedral_normals, octahedral_normals_sampler), first, right_step, down_step).a * 2.0 - 1.0;
        vec2 place = octahedral_read(start + ray * (middle + height / slope), views[index], right, up);
        vec4 texel = textureGrad(sampler2D(octahedral_colors, octahedral_colors_sampler), place, right_step, down_step);
        vec4 seen = textureGrad(sampler2D(octahedral_normals, octahedral_normals_sampler), place, right_step, down_step);
        float share = shares[index] * texel.a;
        color += vec4(texel.rgb * share, share);
        shape += vec4(seen.rgb * 2.0 - 1.0, middle + (seen.a * 2.0 - 1.0) / slope) * share;
        if (share > heaviest) {
            heaviest = share;
            surface_place = place;
            surface_right = right_step;
            surface_down = down_step;
        }
    }

    float covered = max(color.a, 1e-4);
    vec3 shown = color.rgb / covered;
    s.base_color = (octahedral_views.z > 0.5 ? haylen_decode_srgb(shown) : shown) * octahedral_color.rgb;
    s.alpha = color.a * octahedral_color.a;
    s.position = f.world_position + f.ray_direction * (shape.w / covered * f.uv1.y);
#ifndef HAYLEN_CASTER
    vec3 normal = octahedral_turn(f.custom1, shape.xyz / ratios);
    s.normal = dot(normal, normal) > 1e-8 ? normalize(normal) : -f.ray_direction;
    vec3 values = textureGrad(sampler2D(octahedral_surfaces, octahedral_surfaces_sampler), surface_place, surface_right, surface_down).rgb;
    s.occlusion = values.r;
    s.roughness = values.g * octahedral_surface.y;
    s.metallic = values.b * octahedral_surface.x;
    vec3 glow = textureGrad(sampler2D(octahedral_emissions, octahedral_emissions_sampler), surface_place, surface_right, surface_down).rgb;
    s.emission = (octahedral_views.w > 0.5 ? haylen_decode_srgb(glow) : glow) * octahedral_emission.rgb;
#endif
}
@end

// The impostor takes texture coordinates and normals, writes the depth of the point it shows in every pass, and cuts its outline by its mask in the views with the soft filters of the shadows of their lights, the G-buffer, the mask of outlines and the shadow maps with the moments of the variance filters, and casts into the transmittance map of the shadows when it blends, and a blended impostor draws with the variants of `additive` in a view whose camera clears only its depth. A surface that writes its depth draws the two eyes of a headset one after the other, so no variant takes `stereo`.
@variants surface3d (lit) (normal) (uv) [mask] [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] (fragdepth)
@variants surface3d (uv) [mask] [logdepth] (fragdepth)
@variants surface3d (additive) (lit) (normal) (uv) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth] (fragdepth)
@variants surface3d (additive) (uv) [logdepth] (fragdepth)
@variants surface3d (gbuffer) (normal) (uv) [mask] [motion] [logdepth] (fragdepth)
@variants surface3d (caster) (uv) [mask] [depthmoments] (fragdepth)
@variants surface3d (caster) (transmittance) (uv) (fragdepth)
@variants surface3d (outline) (normal) (uv) [mask] [logdepth] (fragdepth)
