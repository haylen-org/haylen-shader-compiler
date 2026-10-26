// Draws the boxes of `graphics2d::Box2D` that the shape program cannot: corners of two radii, borders of a width for each side and the analytic shadows of boxes, each as one quad whose fragment stage turns the distance to the edge into coverage over one pixel. Each feature that costs work compiles into a variant of its own, so a draw pays only for what it shows: `shape` for cut corners and superellipses, `sides` for a color on each side, `dashed` for dashed and dotted borders, `gradient` for the gradients of the background and the border, and `shadow` for the shadows, each also with the feature `lit` for lit canvases. A box reads two records of the instance stream, or three with a gradient, and a shadow two, which one buffer for each record reads at the same instance.
@include haylen/output.glsl

@feature shape HAYLEN_BOX_SHAPE
@feature sides HAYLEN_BOX_SIDES
@feature dashed HAYLEN_BOX_DASHED
@feature gradient HAYLEN_BOX_GRADIENT
@feature shadow HAYLEN_BOX_SHADOW
@feature lit HAYLEN_LIT

@vs box_vs
layout(binding=0) uniform haylen_vs_params {
    mat4 view_projection;
    // 1 when the blend mode of the draw expects colors premultiplied by their alpha, as `multiply` and `screen` do.
    float haylen_premultiply;
    // The size of the viewport of the pass in pixels, which turns lengths of the canvas into pixels.
    vec2 haylen_viewport;
};

in vec2 corner;
// The center and the half size of the box in units of the canvas.
in vec4 box_frame;
// The reach of the quad past the edge, where the edge fades, and the flags of the draw.
in vec2 box_form;
in vec4 box_fill;
// The horizontal and the vertical radius of each corner from the top-left one clockwise, as shares of the width and of the height of the box.
in vec4 box_radii_x;
in vec4 box_radii_y;
#ifdef HAYLEN_BOX_SHAPE
in vec4 box_exponents;
#endif
#ifdef HAYLEN_BOX_SHADOW
// The offset of the shadow from the box, the deviation of its blur, at least half a pixel, and its spread, which an inset shadow takes inward.
in vec4 shadow_shape;
#else
// The widths of the top, right, bottom and left sides, as shares of the height or the width of the box.
in vec4 box_widths;
#ifdef HAYLEN_BOX_SIDES
// The colors of the top, right, bottom and left sides as the bytes of their RGBA, which reach the fragment stage as one integer vector, since the varyings of a modest GPU hold four colors no other way next to the other features.
in uint box_side_top;
in uint box_side_right;
in uint box_side_bottom;
in uint box_side_left;
#else
in vec4 box_border;
#endif
#ifdef HAYLEN_BOX_DASHED
// The length of a dash and of a gap, and 1 for dots instead of dashes.
in vec4 box_dash;
#endif
#ifdef HAYLEN_BOX_GRADIENT
// The position along the gradient of the background and of the border at a point of the box, and their kinds and rows of the ramp texture.
in vec4 box_fill_paint;
in vec4 box_border_paint;
in vec4 box_paints;
#endif
#endif

// The values of a box hold across its quad, so they reach the fragment stage flat.
out vec2 box_point;
flat out vec4 box_size;
flat out vec4 box_corners_x;
flat out vec4 box_corners_y;
flat out vec4 box_color;
#ifdef HAYLEN_BOX_SHAPE
flat out vec4 box_shapes;
#endif
#ifdef HAYLEN_BOX_SHADOW
flat out vec4 box_shadow;
#else
flat out vec4 box_edges;
#ifdef HAYLEN_BOX_SIDES
flat out uvec4 box_sides;
#else
flat out vec4 box_stroke;
#endif
#ifdef HAYLEN_BOX_DASHED
flat out vec4 box_dashes;
#endif
#ifdef HAYLEN_BOX_GRADIENT
flat out vec4 box_fill_gradient;
flat out vec4 box_stroke_gradient;
flat out vec4 box_gradients;
#endif
#endif
flat out float haylen_output_premultiply;
out vec2 haylen_output_point;

// Places the corner of the quad, which reaches past the edge of the box by the reach of its form, or past the blur of an outer shadow, and hands the fragment stage the lengths of the box in units of the canvas. The fragment stage measures from the center of the box, and the edge fades over one pixel, the mean of how far the point of the box moves from one pixel to the next across and down, which the canvas fixes for the whole box since it maps the canvas to the pixels without bending it.
void main() {
    haylen_output_premultiply = haylen_premultiply;
    vec2 center = box_frame.xy;
    vec2 half_size = box_frame.zw;
    vec2 size = half_size * 2.0;
    vec2 across = 0.5 * haylen_viewport.x * vec2(view_projection[0].x, view_projection[1].x);
    vec2 down = 0.5 * haylen_viewport.y * vec2(view_projection[0].y, view_projection[1].y);
    float pixel = max(0.5 * (length(across) + length(down)) / max(abs(across.x * down.y - across.y * down.x), 0.000001), 0.000001);

#ifdef HAYLEN_BOX_SHADOW
    // An outer shadow reaches three deviations of its blur past the box it casts, moved by its offset, while an inset shadow stays inside its box. The deviation is never below half a pixel, so a shadow without a blur keeps the edge of one pixel that every edge has.
    float sigma = shadow_shape.z;
    bool inset = mod(box_form.y, 2.0) >= 1.0;
    vec2 caster = max(half_size + shadow_shape.w, vec2(0.0));
    vec2 middle = inset ? vec2(0.0) : shadow_shape.xy;
    vec2 reach = inset ? half_size + box_form.x : caster + 3.0 * sigma + box_form.x;
    vec2 local = middle + (corner * 2.0 - 1.0) * reach;
    box_shadow = shadow_shape;
#else
    vec2 local = (corner * 2.0 - 1.0) * (half_size + box_form.x);
    box_edges = box_widths * vec4(size.y, size.x, size.y, size.x);
#ifdef HAYLEN_BOX_SIDES
    box_sides = uvec4(box_side_top, box_side_right, box_side_bottom, box_side_left);
#else
    box_stroke = box_border;
#endif
#ifdef HAYLEN_BOX_DASHED
    box_dashes = box_dash;
#endif
#ifdef HAYLEN_BOX_GRADIENT
    box_fill_gradient = box_fill_paint;
    box_stroke_gradient = box_border_paint;
    box_gradients = box_paints;
#endif
#endif

    vec2 world = center + local;
    gl_Position = view_projection * vec4(world, 0.0, 1.0);
    haylen_output_point = world;
    box_point = local;
    box_size = vec4(half_size, pixel, box_form.y);
    box_corners_x = box_radii_x * size.x;
    box_corners_y = box_radii_y * size.y;
    box_color = box_fill;
#ifdef HAYLEN_BOX_SHAPE
    box_shapes = box_exponents;
#endif
}
@end

@fs box_fs
#ifdef HAYLEN_BOX_GRADIENT
layout(binding=0) uniform texture2D box_ramps;
layout(binding=0) uniform sampler box_ramp_sampler;
#endif

in vec2 box_point;
flat in vec4 box_size;
flat in vec4 box_corners_x;
flat in vec4 box_corners_y;
flat in vec4 box_color;
#ifdef HAYLEN_BOX_SHAPE
flat in vec4 box_shapes;
#endif
#ifdef HAYLEN_BOX_SHADOW
flat in vec4 box_shadow;
#else
flat in vec4 box_edges;
#ifdef HAYLEN_BOX_SIDES
flat in uvec4 box_sides;
#else
flat in vec4 box_stroke;
#endif
#ifdef HAYLEN_BOX_DASHED
flat in vec4 box_dashes;
#endif
#ifdef HAYLEN_BOX_GRADIENT
flat in vec4 box_fill_gradient;
flat in vec4 box_stroke_gradient;
flat in vec4 box_gradients;
#endif
#endif

@include_block haylen_output

// The value of the corner of the quarter a point lies in, from four values of the top-left, top-right, bottom-right and bottom-left corners.
float box_pick(vec4 values, vec2 point) {
    return point.x < 0.0 ? (point.y < 0.0 ? values.x : values.w) : (point.y < 0.0 ? values.y : values.z);
}

// The exponent of the corner of the quarter a point lies in, 2 for the round corners that every box without the feature `shape` has.
float box_exponent(vec2 point) {
#ifdef HAYLEN_BOX_SHAPE
    return box_pick(box_shapes, point);
#else
    return 2.0;
#endif
}

// The signed distance from a point to the edge of a corner, negative inside, from the point as a share of the radii past the center of the corner. The corner is the superellipse `x^n + y^n = 1` of its exponent, where 2 is round and 1 a straight cut, and the distance is its implicit function, the norm of the exponent less 1, over the length of its gradient, which holds within a small part of a pixel where the edge fades. The norm divides by the larger share first, so no power overflows far from a small corner.
float box_corner(vec2 share, vec2 radius, float exponent) {
    float larger = max(share.x, share.y);
    if (larger <= 0.0) {
        return -min(radius.x, radius.y);
    }
#ifdef HAYLEN_BOX_SHAPE
    vec2 scaled = max(share / larger, vec2(0.000001));
    float sum = pow(scaled.x, exponent) + pow(scaled.y, exponent);
    float root = pow(sum, 1.0 / exponent);
    vec2 slope = pow(max(scaled / root, vec2(0.000001)), vec2(exponent - 1.0)) / radius;
    return (larger * root - 1.0) / max(length(slope), 0.000001);
#else
    float norm = length(share);
    vec2 slope = share / (norm * radius);
    return (norm - 1.0) / max(length(slope), 0.000001);
#endif
}

// The signed distance from a point to the edge of one corner, past which the point lies toward the corner on both axes, or the distance it had when the point lies outside the region that the radii of the corner take from the corner of the box. A corner without a radius on an axis is sharp.
float box_corner_edge(float distance, vec2 point, vec2 toward, vec2 half_size, vec2 radius, float exponent) {
    vec2 past = point * toward - (half_size - radius);
    if (radius.x > 0.0 && radius.y > 0.0 && past.x > 0.0 && past.y > 0.0) {
        return max(distance, box_corner(past / radius, radius, exponent));
    }
    return distance;
}

// The signed distance from a point to the edge of a box of the half size with the radii of its corners, negative inside. The point measures from the straight sides and from the edge of every corner whose region holds it, and the box takes the larger distance, since a corner whose radius reaches past half a side shares points with the corner across from it.
float box_distance(vec2 point, vec2 half_size, vec4 radii_x, vec4 radii_y) {
#ifdef HAYLEN_BOX_SHAPE
    vec4 exponents = box_shapes;
#else
    vec4 exponents = vec4(2.0);
#endif
    vec2 outside = abs(point) - half_size;
    float distance = min(max(outside.x, outside.y), 0.0) + length(max(outside, vec2(0.0)));
    distance = box_corner_edge(distance, point, vec2(-1.0, -1.0), half_size, vec2(radii_x.x, radii_y.x), exponents.x);
    distance = box_corner_edge(distance, point, vec2(1.0, -1.0), half_size, vec2(radii_x.y, radii_y.y), exponents.y);
    distance = box_corner_edge(distance, point, vec2(1.0, 1.0), half_size, vec2(radii_x.z, radii_y.z), exponents.z);
    return box_corner_edge(distance, point, vec2(-1.0, 1.0), half_size, vec2(radii_x.w, radii_y.w), exponents.w);
}

// How much of the pixel lies inside an edge at the distance, which fades over one pixel.
float box_cover(float distance) {
    return clamp(0.5 - distance / box_size.z, 0.0, 1.0);
}

// Returns a straight color premultiplied by its alpha.
vec4 box_premultiply(vec4 color) {
    return vec4(color.rgb * color.a, color.a);
}

#ifdef HAYLEN_BOX_SHADOW
// The error function, within a few thousandths, for both values at once.
vec2 box_erf(vec2 value) {
    vec2 sign_of = sign(value);
    vec2 size = abs(value);
    vec2 term = 1.0 + (0.278393 + (0.230389 + 0.078108 * (size * size)) * size) * size;
    term *= term;
    return sign_of - sign_of / (term * term);
}

// How far the edge of a corner lies in from its straight side at a height that reaches into the corner, by the superellipse of the corner, which is `(1 - t^n)^(1/n)` across at the share `t` of its vertical radius.
float box_corner_inset(float height, float half_height, vec2 radius, float exponent) {
    float into = height - (half_height - radius.y);
    if (into <= 0.0 || radius.y <= 0.0) {
        return 0.0;
    }
    float share = min(into / radius.y, 1.0);
    return radius.x * (1.0 - pow(max(1.0 - pow(share, exponent), 0.0), 1.0 / exponent));
}

// How much of a row of the caster at a height the blur spreads onto a point across, the difference of two error functions from its left edge to its right edge, which the corners of the row move in.
float box_shadow_row(float across, float height, vec2 half_size, vec4 radii_x, vec4 radii_y, float sigma) {
    vec2 left = height < 0.0 ? vec2(-1.0, -1.0) : vec2(-1.0, 1.0);
    vec2 right = height < 0.0 ? vec2(1.0, -1.0) : vec2(1.0, 1.0);
    float start = half_size.x - box_corner_inset(abs(height), half_size.y, vec2(box_pick(radii_x, left), box_pick(radii_y, left)), box_exponent(left));
    float end = half_size.x - box_corner_inset(abs(height), half_size.y, vec2(box_pick(radii_x, right), box_pick(radii_y, right)), box_exponent(right));
    vec2 integral = 0.5 + 0.5 * box_erf(vec2(across + start, across - end) * (0.70710678 / sigma));
    return integral.x - integral.y;
}

// The coverage of the caster blurred by a Gaussian of the deviation at a point of its frame: exact across each row, which is a difference of error functions, and summed down the rows within three deviations of the point at the middles of four steps, each weighed by the Gaussian.
float box_blurred(vec2 point, vec2 half_size, vec4 radii_x, vec4 radii_y, float sigma) {
    float start = clamp(point.y - 3.0 * sigma, -half_size.y, half_size.y);
    float end = clamp(point.y + 3.0 * sigma, -half_size.y, half_size.y);
    float step_size = (end - start) * 0.25;
    float height = start + step_size * 0.5;
    float value = 0.0;
    for (int index = 0; index < 4; index++) {
        float apart = point.y - height;
        float weight = exp(-0.5 * apart * apart / (sigma * sigma)) * 0.39894228 / sigma;
        value += box_shadow_row(point.x, height, half_size, radii_x, radii_y, sigma) * weight * step_size;
        height += step_size;
    }
    return value;
}

// An outer shadow casts the box moved by its offset and grown by its spread, blurred, outside the box. An inset shadow casts the space around the box moved and shrunk by its spread, blurred, inside the box. The spread grows the radii of the corners that have one, as it grows the box.
void main() {
    vec2 point = box_point;
    vec2 half_size = box_size.xy;
    float spread = box_shadow.w;
    vec2 caster = max(half_size + spread, vec2(0.0));
    vec4 caster_x = max(box_corners_x + spread, vec4(0.0)) * step(vec4(0.000001), box_corners_x);
    vec4 caster_y = max(box_corners_y + spread, vec4(0.0)) * step(vec4(0.000001), box_corners_y);
    float blurred = 0.0;
    if (caster.x > 0.0 && caster.y > 0.0) {
        blurred = clamp(box_blurred(point - box_shadow.xy, caster, caster_x, caster_y, box_shadow.z), 0.0, 1.0);
    }

    float inside = box_cover(box_distance(point, half_size, box_corners_x, box_corners_y));
    bool inset = mod(box_size.w, 2.0) >= 1.0;
    float coverage = inset ? (1.0 - blurred) * inside : blurred * (1.0 - inside);
    haylen_output(vec4(box_color.rgb, box_color.a * coverage));
}
#else

// The weight of the top or bottom side against the left or right side at a point of the border, by the side of the line from the outer corner of its quarter to the inner corner that the point lies on, faded over one pixel, which is where two colors of a corner meet.
float box_side_weight(vec2 point) {
    vec2 inward = box_size.xy - abs(point);
    float horizontal = point.y < 0.0 ? box_edges.x : box_edges.z;
    float vertical = point.x < 0.0 ? box_edges.w : box_edges.y;
    float diagonal = length(vec2(horizontal, vertical));
    if (diagonal <= 0.0) {
        return 0.5;
    }
    return clamp(0.5 + (inward.x * horizontal - inward.y * vertical) / (diagonal * box_size.z), 0.0, 1.0);
}

#ifdef HAYLEN_BOX_SIDES
// A color of a side from the bytes of its RGBA.
vec4 box_side_color(uint bytes) {
    return vec4(uvec4(bytes, bytes >> 8u, bytes >> 16u, bytes >> 24u) & uvec4(255u)) / 255.0;
}
#endif

#ifdef HAYLEN_BOX_DASHED
// How much of the pixel the dashes of one side cover along the length of the side, which fits a whole number of dashes that start and end at its corners, or the dots of the side, round dots as wide as the side that sit in the middle of its band.
float box_dash_side(float along, float side_length, float width, float across) {
    if (width <= 0.0) {
        return 0.0;
    }
    bool dotted = box_dashes.z > 0.5;
    float dash = dotted ? width : box_dashes.x;
    float gap = box_dashes.y;
    float count = max(floor((side_length + gap) / (dash + gap) + 0.5), 1.0);
    float scale = side_length / max(count * dash + (count - 1.0) * gap, 0.000001);
    float cell = (dash + gap) * scale;
    float phase = along - cell * floor(along / cell);
    if (dotted) {
        float from_dot = phase - dash * scale * 0.5;
        from_dot = from_dot > cell * 0.5 ? from_dot - cell : from_dot;
        return box_cover(length(vec2(from_dot, across)) - width * 0.5);
    }
    float inside = phase <= dash * scale ? min(phase, dash * scale - phase) : -min(phase - dash * scale, cell - phase);
    return box_cover(-inside);
}

// How much of the pixel the dashes of the border cover, by the sides that meet at the point, weighed as their colors are.
float box_dash(vec2 point, float weight) {
    vec2 half_size = box_size.xy;
    float top = point.y < 0.0 ? box_edges.x : box_edges.z;
    float side = point.x < 0.0 ? box_edges.w : box_edges.y;
    float horizontal = box_dash_side(point.x + half_size.x, half_size.x * 2.0, top, abs(point.y) - (half_size.y - top * 0.5));
    float vertical = box_dash_side(point.y + half_size.y, half_size.y * 2.0, side, abs(point.x) - (half_size.x - side * 0.5));
    return mix(vertical, horizontal, weight);
}
#endif

#ifdef HAYLEN_BOX_GRADIENT
// The ramp texture holds one gradient in each row, in this many texels.
const float box_ramp_width = 256.0;

// The color of a gradient at a point of the box, from the row of its ramp at its position: along a direction for a linear gradient, out from a center for a radial one and around a center for a conic one. A dithered gradient spreads the rounding of its color to 8 bits with a pattern of noise, so wide gradients show no bands.
vec4 box_gradient(vec4 paint, float kind, float row, vec2 point) {
    float dithered = kind > 3.5 ? 1.0 : 0.0;
    float shape = kind - dithered * 4.0;
    float position = 0.0;
    if (shape < 1.5) {
        position = dot(point, paint.xy) + paint.z;
    } else if (shape < 2.5) {
        position = length((point - paint.xy) * paint.zw);
    } else {
        vec2 offset = point - paint.xy;
        float turn = (dot(offset, offset) > 0.0 ? atan(offset.y, offset.x) - paint.z : 0.0) / 6.28318531;
        position = turn - floor(turn);
    }
    float texel = (0.5 + clamp(position, 0.0, 1.0) * (box_ramp_width - 1.0)) / box_ramp_width;
    vec4 color = textureLod(sampler2D(box_ramps, box_ramp_sampler), vec2(texel, row), 0.0);
    float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    color.rgb = clamp(color.rgb + dithered * (noise - 0.5) / 255.0, 0.0, 1.0);
    return color;
}
#endif

// The fill of the box, its color or the color of its gradient at the point.
vec4 box_fill_color(vec2 point) {
#ifdef HAYLEN_BOX_GRADIENT
    if (box_gradients.x > 0.5) {
        return box_gradient(box_fill_gradient, box_gradients.x, box_gradients.y, point);
    }
#endif
    return box_color;
}

// The border of the box at the point, premultiplied: the color of the border, the colors of the two sides that meet at the point or the color of its gradient.
vec4 box_stroke_color(vec2 point, float weight) {
#ifdef HAYLEN_BOX_GRADIENT
    if (box_gradients.z > 0.5) {
        return box_premultiply(box_gradient(box_stroke_gradient, box_gradients.z, box_gradients.w, point));
    }
#endif
#ifdef HAYLEN_BOX_SIDES
    vec4 horizontal = box_premultiply(box_side_color(point.y < 0.0 ? box_sides.x : box_sides.z));
    vec4 vertical = box_premultiply(box_side_color(point.x < 0.0 ? box_sides.w : box_sides.y));
    return mix(vertical, horizontal, weight);
#else
    return box_premultiply(box_stroke);
#endif
}

// The fill covers the box inside its border, whose inner edge lies in from each side by the width of the side, with corners that lose the widths of their sides from their radii, and the border covers the band between the two edges. The gaps of a dashed border show the fill, and the coverage of the far side of a box thinner than a pixel is taken away again, so it covers only what it crosses.
void main() {
    vec2 point = box_point;
    vec2 half_size = box_size.xy;
    vec4 edges = box_edges;
    float outer_distance = box_distance(point, half_size, box_corners_x, box_corners_y);
    float beyond = box_cover(outer_distance + 2.0 * min(half_size.x, half_size.y));
    float outer = max(box_cover(outer_distance) - beyond, 0.0);

    vec2 inner_center = vec2(edges.w - edges.y, edges.x - edges.z) * 0.5;
    vec2 inner_half = half_size - vec2(edges.w + edges.y, edges.x + edges.z) * 0.5;
    float inner = 0.0;
    if (inner_half.x > 0.0 && inner_half.y > 0.0) {
        vec4 inner_x = max(box_corners_x - edges.wyyw, vec4(0.0));
        vec4 inner_y = max(box_corners_y - edges.xxzz, vec4(0.0));
        inner = max(min(box_cover(box_distance(point - inner_center, inner_half, inner_x, inner_y)), outer + beyond) - beyond, 0.0);
    }

    float weight = box_side_weight(point);
    vec4 fill = box_premultiply(box_fill_color(point));
    vec4 band = box_stroke_color(point, weight);
#ifdef HAYLEN_BOX_DASHED
    band = mix(fill, band, box_dash(point, weight));
#endif
    vec4 painted = fill * inner + band * max(outer - inner, 0.0);
    haylen_output(vec4(painted.rgb / max(painted.a, 0.0001), painted.a));
}
#endif
@end

@program box box_vs box_fs
@variants box [shape] [sides] [dashed] [gradient] [lit]
@variants box (shadow) [shape] [lit]
