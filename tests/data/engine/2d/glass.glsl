// Draws glass over the image behind it: `glass` in the shape of a rounded rectangle or an ellipse, which the fragment stage measures, and `glass_mesh` in the triangles of a polygon, whose vertices hold their depth inside the outline and the direction away from it.
@include haylen/material.glsl

@fs glass_fs
@include_block haylen_fragment
layout(binding=1) uniform glass_fs_params {
    // Look: z is the distance of the refraction and w the strength of the rim, with distances in units of the canvas.
    vec4 look;
    // The tint, mixed over the image behind by its alpha.
    vec4 tint;
    // Rim: x is the width of the band of the rim.
    vec4 rim;
    // The rows of the color matrix that grades the straight colors behind, with the saturation and the brightness folded in, and its offsets.
    vec4 grade_red;
    vec4 grade_green;
    vec4 grade_blue;
    vec4 grade_alpha;
    vec4 grade_offset;
};

#ifdef HAYLEN_MESH
layout(binding=2) uniform glass_polygon_params {
    // Form: x is the length that the edge of a polygon fades over, y the width of its border, z half its shorter side and w its turn.
    vec4 polygon_form;
    // The colors of the fill and the border.
    vec4 polygon_fill;
    vec4 polygon_border;
};

// The direction away from the edge of a polygon in its own frame, which its vertices hold from 0 to 1.
vec2 glass_normal() {
    vec2 direction = color.xy * 2.0 - 1.0;
    float size = length(direction);
    return size > 0.0001 ? direction / size : vec2(0.0, -1.0);
}

// Paints the glass inside the border of a polygon and the border over its band, faded by how much of the pixel the polygon covers.
vec4 glass_paint(vec4 fill, float depth) {
    float outer = clamp(0.5 + depth / polygon_form.x, 0.0, 1.0);
    float inner = clamp(0.5 + (depth - polygon_form.y) / polygon_form.x, 0.0, 1.0);
    vec4 painted = vec4(fill.rgb * fill.a, fill.a) * inner + vec4(polygon_border.rgb * polygon_border.a, polygon_border.a) * (outer - inner);
    return vec4(painted.rgb / max(painted.a, 0.0001), painted.a);
}
#else
// The direction away from the edge at a point of the frame of the shape, from the rounded corner the point lies by or the side it lies nearest to, or across the ellipse.
vec2 glass_normal(vec2 point) {
    vec2 side = vec2(point.x < 0.0 ? -1.0 : 1.0, point.y < 0.0 ? -1.0 : 1.0);
    vec2 half_size = haylen_shape_frame.zw;
    if (haylen_shape_form.w > 0.5) {
        vec2 slope = point / max(half_size * half_size, vec2(0.000001));
        return dot(slope, slope) > 0.0 ? normalize(slope) : vec2(0.0, -1.0);
    }
    vec4 radii = haylen_shape_radii;
    float radius = point.x < 0.0 ? (point.y < 0.0 ? radii.x : radii.w) : (point.y < 0.0 ? radii.y : radii.z);
    vec2 corner = abs(point) - half_size + radius;
    if (corner.x > 0.0 && corner.y > 0.0) {
        return normalize(corner) * side;
    }
    return corner.x > corner.y ? vec2(side.x, 0.0) : vec2(0.0, side.y);
}
#endif

// Glass shows the image behind its shape, bent outward near the edge by the refraction, graded and tinted, with the rim of light over it, and leaves the edge to the coverage of the shape. The image behind holds premultiplied colors, so where it is transparent the glass shows only its tint and its rim. A glass without a refraction and a rim needs no direction away from its edge, which the branch on its uniforms skips.
void main() {
#ifdef HAYLEN_MESH
    vec2 point = haylen_output_point;
    float depth = uv.x;
    float turn = polygon_form.w;
    float half_side = polygon_form.z;
    vec4 fill_color = polygon_fill;
#else
    vec2 point = haylen_shape_frame.xy;
    float depth = -haylen_shape_distance();
    float turn = haylen_transform.x;
    float half_side = haylen_shape_form.z;
    vec4 fill_color = color;
#endif
    vec2 shift = vec2(0.0);
    float light = 0.0;
    if (look.z > 0.0 || look.w > 0.0) {
#ifdef HAYLEN_MESH
        vec2 local = glass_normal();
#else
        vec2 local = glass_normal(point);
#endif
        vec2 normal = vec2(local.x * cos(turn) - local.y * sin(turn), local.x * sin(turn) + local.y * cos(turn));

        float refraction = look.z;
        float band = min(refraction * 3.0, half_side);
        float bend = band > 0.0 ? clamp(1.0 - depth / band, 0.0, 1.0) : 0.0;
        shift = normal * refraction * bend * bend;

        float pixel = 0.5 * (length(dFdx(point)) + length(dFdy(point)));
        float width = max(rim.x, pixel);
        float facing = dot(normal, vec2(-0.70710678, -0.70710678));
        float catches = clamp(0.2 + 0.8 * max(facing, 0.0) + 0.4 * max(-facing, 0.0), 0.0, 1.0);
        light = look.w * catches * (1.0 - smoothstep(0.0, width, depth));
    }
    vec4 behind = haylen_backdrop(shift);

    vec4 straight = vec4(behind.rgb / max(behind.a, 0.0001), behind.a);
    vec4 graded = vec4(dot(grade_red, straight), dot(grade_green, straight), dot(grade_blue, straight), dot(grade_alpha, straight)) + grade_offset;
    float alpha = clamp(graded.a, 0.0, 1.0);
    vec4 glass = vec4(max(graded.rgb, vec3(0.0)) * alpha, alpha);
    glass = vec4(tint.rgb * tint.a, tint.a) + glass * (1.0 - tint.a);
    glass = vec4(light) + glass * (1.0 - light);

    vec4 fill = vec4(glass.rgb / max(glass.a, 0.0001), glass.a) * fill_color;
#ifdef HAYLEN_MESH
    haylen_output(glass_paint(fill, depth));
#else
    haylen_output(haylen_shape_paint(fill));
#endif
}
@end

@program glass haylen_vs glass_fs
@variants glass shape
@variants glass (mesh)
