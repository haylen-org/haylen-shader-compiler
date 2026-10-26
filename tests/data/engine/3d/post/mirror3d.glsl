// A 3D view mirrored over a line through its center, or turned into the wedges of a kaleidoscope around it.
@include haylen/3d/post3d.glsl

@fs mirror3d_fs
@include_block haylen_post3d_fragment

// The mode, 0 for the left half over the right one, 1 for the right over the left, 2 for the top over the bottom, 3 for the bottom over the top and 4 for the kaleidoscope, the count of its wedges and the turn of the wedges in radians, then the center from 0 to 1.
layout(binding=2) uniform mirror3d_params {
    vec4 fold;
    vec4 middle;
};

vec4 haylen_post(HaylenPost p) {
    // A tile of a capture holds only its part of the image, which it shows as it is.
    if (any(greaterThan(haylen_post_image_place.zw, haylen_post_size.xy + 0.5))) {
        return p.color;
    }

    vec2 away = p.uv - middle.xy;
    vec2 size = haylen_post_size.xy;
    if (fold.x < 0.5) {
        away.x = -abs(away.x);
    } else if (fold.x < 1.5) {
        away.x = abs(away.x);
    } else if (fold.x < 2.5) {
        away.y = -abs(away.y);
    } else if (fold.x < 3.5) {
        away.y = abs(away.y);
    } else {
        vec2 pixels = away * size;
        float wedge = 6.2831853 / fold.y;
        float angle = dot(pixels, pixels) > 0.0 ? atan(pixels.y, pixels.x) - fold.z : 0.0;
        float turned = abs(mod(angle, wedge) - wedge * 0.5) + fold.z;
        away = length(pixels) * vec2(cos(turned), sin(turned)) / size;
    }

    // A place past an edge of the image mirrors back into it, so no wedge shows a border.
    vec2 place = 1.0 - abs(mod(middle.xy + away, 2.0) - 1.0);
    return haylen_post_read(place);
}

@include_block haylen_post3d_main
@end

@program mirror3d haylen_post3d_vs mirror3d_fs
