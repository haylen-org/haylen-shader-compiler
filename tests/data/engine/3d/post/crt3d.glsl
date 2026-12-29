// The colors that a 3D view writes as the tube of an old screen shows them: lines that the beam leaves dark between them, a mask of red, green and blue stripes and the bulge of the glass.
@include haylen/3d/post3d.glsl

@fs crt3d_fs
@include_block haylen_post3d_fragment

// How dark the gaps between the lines are, the height of a line in points, how strong the mask of the phosphors is and the width of one of its triads in points, then how far the glass bulges and how dark its corners are.
layout(binding=2) uniform crt3d_params {
    vec4 beam;
    vec4 glass;
};

vec4 haylen_post(HaylenPost p) {
    vec2 size = haylen_post_image_place.zw;
    vec2 place = haylen_post_image_pixel(p.pixel) / size;
    vec2 from_center = place * 2.0 - 1.0;
    vec2 bent = from_center;
    vec4 color = p.color;
    float inside = 1.0;

    // A tile of a capture holds only its part of the image, so its glass stays flat.
    bool whole = all(lessThan(size, haylen_post_size.xy + 0.5));
    if (glass.x > 0.0 && whole) {
        bent = from_center * (1.0 + glass.x * from_center.yx * from_center.yx);
        vec2 within = (1.0 - abs(bent)) * 0.5 * size;
        inside = clamp(min(within.x, within.y) + 0.5, 0.0, 1.0);
        color = haylen_post_read(clamp(bent * 0.5 + 0.5, vec2(0.0), vec2(1.0)));
    }

    vec2 pixel = (bent * 0.5 + 0.5) * size;
    float line = max(beam.y * haylen_post_points(), 2.0);
    float gap = 0.5 + 0.5 * cos(pixel.y / line * 6.2831853);
    float brightness = dot(color.rgb, vec3(0.299, 0.587, 0.114));

    // A bright line swells into the gap beside it, as the beam does.
    color.rgb *= 1.0 - beam.x * gap * (1.0 - 0.5 * clamp(brightness, 0.0, 1.0));
    if (beam.z > 0.0) {
        float triad = max(floor(beam.w * haylen_post_points() + 0.5), 3.0);
        float stripe = fract(floor(haylen_post_image_pixel(p.pixel).x) / triad) * 3.0;
        vec3 lit = vec3(stripe < 1.0 ? 1.0 : 0.0, stripe >= 1.0 && stripe < 2.0 ? 1.0 : 0.0, stripe >= 2.0 ? 1.0 : 0.0);
        color.rgb *= mix(vec3(1.0), lit * 1.6 + 0.4, beam.z);
    }

    float corner = clamp(1.0 - glass.y * dot(from_center * from_center, from_center.yx * from_center.yx) * 0.5, 0.0, 1.0);
    return vec4(clamp(color.rgb, vec3(0.0), vec3(max(color.a, 1.0))) * corner * inside, mix(1.0, color.a, inside));
}

@include_block haylen_post3d_main
@end

@program crt3d haylen_post3d_vs crt3d_fs
