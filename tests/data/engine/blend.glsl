@include haylen/output.glsl

@feature lit HAYLEN_LIT
@feature filtered HAYLEN_BLEND_FILTERED

@vs blend_vs
layout(binding=0) uniform blend_vs_params {
    mat4 view_projection;
    // The corner where the image starts in xy and the edge along its rows in zw.
    vec4 placement;
    // The edge along its columns in xy.
    vec4 columns;
    // 1 when the blend mode of the draw expects colors premultiplied by their alpha.
    float premultiply;
};

in vec2 corner;
out vec2 uv;
flat out float haylen_output_premultiply;
out vec2 haylen_output_point;

void main() {
    haylen_output_point = placement.xy + corner.x * placement.zw + corner.y * columns.xy;
    gl_Position = view_projection * vec4(haylen_output_point, 0.0, 1.0);
    uv = corner;
    haylen_output_premultiply = premultiply;
}
@end

@fs blend_fs
layout(binding=1) uniform blend_fs_params {
    // Settings: x is the pattern, y the progress, z is 1 when reversed and w the page turn angle.
    vec4 settings;
    // Shape: xy is the center, z the dissolve cell size and w the largest pixelate block.
    vec4 shape;
    vec4 color;
    // Image: xy is the pixel size of the first image and z the aspect of the area.
    vec4 image;
    // Fade: x is the opacity the whole result takes, y is 1 when the first image holds premultiplied colors that the blend of the draw takes straight, as the image of a group, and z the size in units of the canvas of the cells that dither the share of a mask that shows, or 0.
    vec4 fade;
    // The rows of the color matrix of the filter of a group, which the `filtered` variant applies to the straight colors of the first image, and its offsets.
    vec4 grade_red;
    vec4 grade_green;
    vec4 grade_blue;
    vec4 grade_alpha;
    vec4 grade_offset;
};
layout(binding=0) uniform texture2D from_texture;
layout(binding=1) uniform texture2D to_texture;
layout(binding=0) uniform sampler blend_sampler;

in vec2 uv;

@include_block haylen_output

const float PI = 3.14159265;
const float EDGE = 0.04;

// The `filtered` variant grades the premultiplied colors of the first image through the color matrix of the filter of a group, on their straight colors, so the colors of a group cost no pass of their own.
vec4 sample_from(vec2 point) {
    vec4 color = texture(sampler2D(from_texture, blend_sampler), point);
#ifdef HAYLEN_BLEND_FILTERED
    vec4 straight = vec4(color.rgb / max(color.a, 0.0001), color.a);
    vec4 graded = clamp(vec4(dot(grade_red, straight), dot(grade_green, straight), dot(grade_blue, straight), dot(grade_alpha, straight)) + grade_offset, 0.0, 1.0);
    color = vec4(graded.rgb * graded.a, graded.a);
#endif
    return color;
}

vec4 sample_to(vec2 point) {
    return texture(sampler2D(to_texture, blend_sampler), point);
}

// Stretches the progress past the edge width so the first image is whole at 0 and the second one is whole at 1.
float reveal(float threshold, float progress, float edge) {
    return clamp((progress * (1.0 + edge) - threshold) / edge, 0.0, 1.0);
}

float hash(vec2 cell) {
    return fract(sin(dot(cell, vec2(12.9898, 78.233))) * 43758.5453);
}

vec4 dissolve(float progress) {
    vec2 cell = floor(uv * image.xy / max(shape.z, 1.0));
    return mix(sample_from(uv), sample_to(uv), reveal(hash(cell), progress, EDGE));
}

vec4 pixelate(float progress) {
    float block = max(1.0, shape.w * (1.0 - abs(progress * 2.0 - 1.0)));
    vec2 point = clamp((floor(uv * image.xy / block) + 0.5) * block / image.xy, vec2(0.0), vec2(1.0));
    return progress < 0.5 ? sample_from(point) : sample_to(point);
}

vec4 radial(float progress) {
    // The hand starts at twelve o'clock and turns clockwise on screen, where y grows downward.
    vec2 offset = (uv - shape.xy) * vec2(image.z, 1.0);
    float angle = atan(offset.x, -offset.y);
    float turn = (angle < 0.0 ? angle + 2.0 * PI : angle) / (2.0 * PI);
    turn = settings.z > 0.5 ? 1.0 - turn : turn;
    return mix(sample_from(uv), sample_to(uv), reveal(turn, progress, 0.005));
}

vec4 iris(float progress) {
    vec2 scale = vec2(image.z, 1.0);
    vec2 center = shape.xy * scale;
    float reach = max(max(length(center), length(center - vec2(scale.x, 0.0))), max(length(center - vec2(0.0, 1.0)), length(center - scale)));
    float radius = reach * abs(progress * 2.0 - 1.0);
    float inside = 1.0 - smoothstep(radius - 0.004, radius, length(uv * scale - center));
    vec4 picture = progress < 0.5 ? sample_from(uv) : sample_to(uv);
    return mix(color, picture, inside);
}

vec4 page_turn(float progress) {
    // The page is measured along the axis opposite to its motion, from 0 at the edge that stays down to 1 at the edge that lifts first.
    vec2 axis = -vec2(cos(settings.w), sin(settings.w));
    float low = min(min(dot(vec2(0.0, 0.0), axis), dot(vec2(1.0, 0.0), axis)), min(dot(vec2(0.0, 1.0), axis), dot(vec2(1.0, 1.0), axis)));
    float high = max(max(dot(vec2(0.0, 0.0), axis), dot(vec2(1.0, 0.0), axis)), max(dot(vec2(0.0, 1.0), axis), dot(vec2(1.0, 1.0), axis)));
    float span = high - low;
    float along = (dot(uv, axis) - low) / span;

    // The page wraps around a cylinder whose fold line moves from the lifting edge until the whole page has turned past the other edge.
    float radius = 0.08;
    float fold = mix(1.0, -radius, progress);
    if (along > fold + radius) {
        float shadow = 1.0 - (1.0 - clamp((along - fold - radius) / 0.06, 0.0, 1.0)) * 0.45 * (1.0 - progress);
        vec4 revealed = sample_to(uv);
        return vec4(revealed.rgb * shadow, revealed.a);
    }

    // Each point is covered by the highest layer of paper: the turned back lying flat, the back of the curl, the front of the curl or the flat page.
    float back = 2.0 * fold - along + PI * radius;
    float front = along;
    float shade = 1.0;
    if (along > fold) {
        float bend = asin(clamp((along - fold) / radius, 0.0, 1.0));
        back = fold + radius * (PI - bend);
        front = fold + radius * bend;
        shade = 1.0 - 0.35 * sin(bend);
    }
    if (back <= 1.0) {
        vec3 paper = mix(sample_from(uv + axis * (back - along) * span).rgb, vec3(0.92), 0.75);
        return vec4(paper * (0.85 + 0.15 * shade), 1.0);
    }
    if (front <= 1.0) {
        vec4 page = sample_from(uv + axis * (front - along) * span);
        return vec4(page.rgb * shade, page.a);
    }
    return sample_to(uv);
}

// The threshold of a cell of the canvas in the ordered dither of four by four cells, from the bits of its column and row read in reverse, so each step of a share turns on the cell farthest from those already on.
float dither_threshold(vec2 cell) {
    ivec2 at = ivec2(mod(floor(cell), 4.0));
    int mixed = at.x ^ at.y;
    int order = ((mixed & 1) << 3) | ((at.y & 1) << 2) | (((mixed >> 1) & 1) << 1) | ((at.y >> 1) & 1);
    return (float(order) + 0.5) / 16.0;
}

// The point of the images at the middle of the cell of the canvas that the pixel lies in, through how the point of the canvas and the point of the images change from one pixel to the next, so every pixel of a cell reads the same coverage.
vec2 cell_middle(float size) {
    vec2 point = haylen_output_point;
    vec2 shift = (floor(point / size) + 0.5) * size - point;
    vec2 across = dFdx(point);
    vec2 down = dFdy(point);
    float determinant = across.x * down.y - down.x * across.y;
    vec2 steps = vec2(shift.x * down.y - down.x * shift.y, across.x * shift.y - shift.x * across.y) / (abs(determinant) > 0.0000001 ? determinant : 0.0000001);
    return uv + steps.x * dFdx(uv) + steps.y * dFdy(uv);
}

// The first image shows where the second one covers, or where it does not when reversed, and the progress moves from the whole first image to the masked one. The share that shows takes the opacity, and a dither shows each cell of the canvas whole where the share at the middle of the cell passes its threshold and not at all elsewhere.
vec4 masked(float progress) {
    float cover = sample_to(fade.z > 0.0 ? cell_middle(fade.z) : uv).a;
    cover = settings.z > 0.5 ? 1.0 - cover : cover;
    float share = mix(1.0, cover, progress) * fade.x;
    if (fade.z > 0.0) {
        share = step(dither_threshold(haylen_output_point / fade.z), share);
    }
    return sample_from(uv) * share;
}

void main() {
    float progress = settings.y;
    vec4 result;
    if (settings.x < 0.5) {
        result = dissolve(progress);
    } else if (settings.x < 1.5) {
        result = pixelate(progress);
    } else if (settings.x < 2.5) {
        result = radial(progress);
    } else if (settings.x < 3.5) {
        result = iris(progress);
    } else if (settings.x < 4.5) {
        result = page_turn(progress);
    } else {
        result = masked(progress);
    }
    if (settings.x < 4.5) {
        result *= fade.x;
    }
    if (fade.y > 0.5) {
        result.rgb /= max(result.a, 0.0001);
    }
    haylen_output(result);
}
@end

@program blend blend_vs blend_fs
@variants blend [filtered] [lit]
