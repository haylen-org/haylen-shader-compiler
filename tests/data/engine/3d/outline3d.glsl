// The outlines of the mesh instances of a 3D view, from the mask that the instances draw into through the pass `outline` of `haylen/surface3d.glsl`, which holds in each pixel the share that outlined surfaces cover, the share of it in sight and the style times the first share. The exact distance to the nearest covered pixel splits into two searches: `outline3d_search` finds along each row the nearest pixel covered in sight and the nearest covered behind other surfaces, and `outline3d_edge` finds along each column the nearest of those and draws the outline over the destination of the view.
@include haylen/screen.glsl

@fs outline3d_search_fs
// The radius in pixels that the search reads on each side of a pixel.
layout(binding=0) uniform outline3d_search_params {
    vec4 settings;
};
@sample_type mask_image float
@sampler_type mask_sampler nonfiltering
layout(binding=0) uniform texture2D mask_image;
layout(binding=0) uniform sampler mask_sampler;

out vec4 frag_color;

// Writes the distance in pixels to the nearest pixel of the row covered in sight and its style, then the same for a pixel covered behind other surfaces, each distance over 255 and 1 where none lies within the radius.
void main() {
    ivec2 at = ivec2(gl_FragCoord.xy);
    int width = textureSize(sampler2D(mask_image, mask_sampler), 0).x;
    int radius = int(settings.x);
    float seen = 255.0;
    float seen_style = 0.0;
    float hidden = 255.0;
    float hidden_style = 0.0;
    // The search reads only the pixels of the row inside the image.
    int first = max(-radius, -at.x);
    int last = min(radius, width - 1 - at.x);
    for (int offset = first; offset <= last; ++offset) {
        vec4 mask = texelFetch(sampler2D(mask_image, mask_sampler), ivec2(at.x + offset, at.y), 0);
        float gap = abs(float(offset));
        float style = mask.b / max(mask.r, 1e-6);
        if (mask.g > 0.0 && gap < seen) {
            seen = gap;
            seen_style = style;
        }
        if (mask.r - mask.g > 0.0 && gap < hidden) {
            hidden = gap;
            hidden_style = style;
        }
    }
    frag_color = vec4(seen / 255.0, seen_style, hidden / 255.0, hidden_style);
}
@end

@fs outline3d_edge_fs
// The settings: the radius in pixels of the view that the search read in the first number, and the size of the view in pixels in the last two. The area is the rectangle that the view covers in pixels of the destination, and the lines are the lines of the display that the view covers, 0 for all of them, 1 for columns and 2 for rows, with their parity. Each style takes two rows: its color in the encoding of the output with its alpha, and its width in pixels of the view with the share of its alpha behind other surfaces.
layout(binding=0) uniform outline3d_edge_params {
    vec4 settings;
    vec4 area;
    vec4 lines;
    vec4 styles[32];
};
@sample_type search_image float
@sampler_type search_sampler nonfiltering
layout(binding=0) uniform texture2D search_image;
layout(binding=0) uniform sampler search_sampler;
@sample_type mask_image float
@sampler_type mask_sampler nonfiltering
layout(binding=1) uniform texture2D mask_image;
layout(binding=1) uniform sampler mask_sampler;

in vec2 uv;
out vec4 frag_color;

// The outline of a style at its distance from the covered pixels, which fades over its last pixel. A style is its place among the 16 styles of the view over 15.
vec4 outline3d_paint(float gap, float style, float share) {
    int index = int(style * 15.0 + 0.5) * 2;
    float alpha = clamp(styles[index + 1].x + 0.5 - gap, 0.0, 1.0) * styles[index].a * share;
    return vec4(styles[index].rgb * alpha, alpha);
}

// The outline in sight draws over the one behind other surfaces, and both leave the share of the pixel that the instances cover, so the outline meets the smoothed edge of the instance.
void main() {
    if (lines.x > 0.5) {
        vec2 pixel = floor(area.xy + uv * area.zw);
        float line = lines.x > 1.5 ? pixel.y : pixel.x;
        if (mod(line, 2.0) != lines.y) {
            discard;
        }
    }

    ivec2 size = ivec2(settings.zw);
    ivec2 at = min(ivec2(uv * settings.zw), size - 1);
    int radius = int(settings.x);
    float seen = 1e9;
    float seen_style = 0.0;
    float hidden = 1e9;
    float hidden_style = 0.0;
    // The search reads only the pixels of the column inside the image.
    int first = max(-radius, -at.y);
    int last = min(radius, size.y - 1 - at.y);
    for (int offset = first; offset <= last; ++offset) {
        vec4 row = texelFetch(sampler2D(search_image, search_sampler), ivec2(at.x, at.y + offset), 0);
        float across = float(offset);
        if (row.r < 1.0) {
            float gap = length(vec2(row.r * 255.0, across));
            if (gap < seen) {
                seen = gap;
                seen_style = row.g;
            }
        }
        if (row.b < 1.0) {
            float gap = length(vec2(row.b * 255.0, across));
            if (gap < hidden) {
                hidden = gap;
                hidden_style = row.a;
            }
        }
    }

    vec4 color = vec4(0.0);
    if (hidden < 1e8) {
        int index = int(hidden_style * 15.0 + 0.5) * 2;
        color = outline3d_paint(hidden, hidden_style, styles[index + 1].y);
    }
    if (seen < 1e8) {
        vec4 over = outline3d_paint(seen, seen_style, 1.0);
        color = over + color * (1.0 - over.a);
    }

    float covered = texelFetch(sampler2D(mask_image, mask_sampler), at, 0).r;
    frag_color = color * (1.0 - covered);
}
@end

@program outline3d_search screen_vs outline3d_search_fs
@program outline3d_edge screen_vs outline3d_edge_fs
