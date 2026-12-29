// The colors that a 3D view writes, printed as dots on a turned grid: the four inks of a press, each on a grid of its own angle, or one ink on paper, whose dots grow where the image darkens.
@include haylen/3d/post3d.glsl

@fs halftone3d_fs
@include_block haylen_post3d_fragment

// The mode, 0 for the four inks and 1 for one ink, the side of a cell in points, the turn of the grid in radians and the share of the effect, then the ink and the paper of the mode of one ink.
layout(binding=2) uniform halftone3d_params {
    vec4 grid;
    vec4 ink_color;
    vec4 paper_color;
};

// The colors take the ink of a cell: the cyan, magenta and yellow left once the black takes what they share, and the black, or the darkness of the color for one ink.
float halftone3d_ink(vec3 color, int ink) {
    if (ink == 4) {
        return 1.0 - dot(color, vec3(0.299, 0.587, 0.114));
    }
    float black = 1.0 - max(color.r, max(color.g, color.b));
    if (ink == 3) {
        return black;
    }
    return black > 0.999 ? 0.0 : clamp((1.0 - color[ink] - black) / (1.0 - black), 0.0, 1.0);
}

// The share of the pixel that the dots of the four nearest cells cover. A dot of a full ink reaches the corners of its cell.
float halftone3d_cover(vec2 pixel, float side, float angle, int ink) {
    mat2 turn = mat2(cos(angle), sin(angle), -sin(angle), cos(angle));
    vec2 cell = pixel * turn / side;
    vec2 first = floor(cell - 0.5);
    float cover = 0.0;
    for (int index = 0; index < 4; ++index) {
        vec2 center = first + vec2(float(index & 1), float(index >> 1)) + 0.5;
        vec2 place = (turn * center * side - haylen_post_image_place.xy) * haylen_post_size.zw;
        vec4 color = haylen_post_read(clamp(place, vec2(0.0), vec2(1.0)));
        float amount = halftone3d_ink(clamp(color.a > 0.0 ? color.rgb / color.a : vec3(0.0), 0.0, 1.0), ink);
        float radius = sqrt(amount) * 0.7071 * side;
        cover = max(cover, amount > 0.004 ? clamp(radius + 0.5 - length(cell - center) * side, 0.0, 1.0) : 0.0);
    }
    return cover;
}

vec4 haylen_post(HaylenPost p) {
    vec2 pixel = haylen_post_image_pixel(p.pixel);
    float side = max(grid.y * haylen_post_points(), 2.0);
    vec3 printed = vec3(1.0);
    if (grid.x > 0.5) {
        printed = mix(paper_color.rgb, ink_color.rgb, halftone3d_cover(pixel, side, grid.z, 4));
    } else {
        float angles[4] = float[4](0.2618, 1.309, 0.0, 0.7854);
        for (int ink = 0; ink < 4; ++ink) {
            float cover = halftone3d_cover(pixel, side, grid.z + angles[ink], ink);
            vec3 taken = ink == 0 ? vec3(1.0, 0.0, 0.0) : ink == 1 ? vec3(0.0, 1.0, 0.0) : ink == 2 ? vec3(0.0, 0.0, 1.0) : vec3(1.0);
            printed *= 1.0 - taken * cover;
        }
    }
    return vec4(mix(p.color.rgb, printed * p.color.a, grid.w), p.color.a);
}

@include_block haylen_post3d_main
@end

@program halftone3d haylen_post3d_vs halftone3d_fs
