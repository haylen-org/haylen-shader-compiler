// The colors of a 3D view blurred along the rows and then along the columns: by the bell of Gauss, by an even box or by a filter that keeps the edges between unlike colors.
@include haylen/3d/post3d.glsl

@feature vertical BLUR3D_VERTICAL
@variants blur3d [vertical] [stereo]

@fs blur3d_fs
@include_block haylen_post3d_fragment

// The mode, 0 for the bell, 1 for the box and 2 for the one that keeps edges, the radius in points, the difference of color that the last one takes as an edge and the farthest that the view reads in pixels, 0 for no bound.
layout(binding=2) uniform blur3d_params {
    vec4 blur;
};

const int blur3d_taps = 16;

vec4 haylen_post(HaylenPost p) {
    float radius = blur.y * haylen_post_points();
    radius = blur.w > 0.0 ? min(radius, blur.w) : radius;
    if (radius < 0.5) {
        return p.color;
    }

    int count = int(min(ceil(radius), float(blur3d_taps)));
    float gap = radius / float(count);
#ifdef BLUR3D_VERTICAL
    vec2 along = vec2(0.0, gap * haylen_post_size.w);
#else
    vec2 along = vec2(gap * haylen_post_size.z, 0.0);
#endif
    vec4 sum = p.color;
    float total = 1.0;
    for (int tap = 1; tap <= count; ++tap) {
        float share = float(tap) / float(count);
        float weight = blur.x > 0.5 && blur.x < 1.5 ? 1.0 : exp(-2.0 * share * share);
        for (int side = 0; side < 2; ++side) {
            vec4 color = haylen_post_read(p.uv + along * float(tap) * (side == 0 ? 1.0 : -1.0));
            float taken = weight;
            if (blur.x > 1.5) {
                vec4 change = (color - p.color) / blur.z;
                taken *= exp(-0.5 * dot(change, change));
            }
            sum += color * taken;
            total += taken;
        }
    }
    return sum / total;
}

@include_block haylen_post3d_main
@end

@program blur3d haylen_post3d_vs blur3d_fs
