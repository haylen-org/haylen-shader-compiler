// The lines of a drawing over the light of a 3D view, along the edges that its depth, its normals, its instances and its colors show. A line lies on the nearer side of an edge of depth, so it keeps its width and never leaves the surface it belongs to.
@include haylen/3d/post3d.glsl

@fs edgelines3d_fs
@include_block haylen_post3d_fragment
@include_block haylen_post3d_depth
@include_block haylen_post3d_normals

// The color of the lines and the color behind them in linear light with their alpha, then how far a surface steps away from its plane as a share of its distance, the cosine of the turn of its normals and the step of its colors that draw a line, with 1 where the borders of the instances draw one, and last the width of the lines in points and the distance in meters where they end, 0 for none.
layout(binding=2) uniform edgelines3d_params {
    vec4 line_color;
    vec4 background_color;
    vec4 thresholds;
    vec4 shape;
};

// How far a point lies past the plane that the pixel and the point on its other side span, as a share of the distance of the pixel. The reciprocal of the distance runs straight across the image of a plane in perspective, and the distance itself without it.
float edgelines3d_step(float center, float beside, float opposite) {
    if (abs(haylen_post_view_offsets.z) > 0.5) {
        return (2.0 / center - 1.0 / opposite - 1.0 / beside) * center;
    }
    return (beside - 2.0 * center + opposite) / center;
}

float edgelines3d_distance(vec2 place) {
    return haylen_post_surface(place) ? haylen_post_distance(place) : 1e9;
}

float edgelines3d_brightness(vec2 place) {
    vec3 color = haylen_post_read(place).rgb;
    float light = dot(color, vec3(0.2126, 0.7152, 0.0722));
    return haylen_post_view_info.w > 0.5 ? light : light / (1.0 + light);
}

vec4 haylen_post(HaylenPost p) {
    vec4 base = mix(p.color, vec4(background_color.rgb, 1.0), background_color.a);
    vec2 reach = max(shape.x * haylen_post_points(), 1.0) * haylen_post_size.zw;
    vec2 places[4] = vec2[4](p.uv + vec2(reach.x, 0.0), p.uv + vec2(0.0, reach.y), p.uv - vec2(reach.x, 0.0), p.uv - vec2(0.0, reach.y));
    float edge = 0.0;

    if (thresholds.z > 0.0) {
        float brightness = edgelines3d_brightness(p.uv);
        float change = max(abs(edgelines3d_brightness(places[0]) - brightness), abs(edgelines3d_brightness(places[1]) - brightness));
        edge = smoothstep(thresholds.z, thresholds.z * 1.5, change);
    }

    float center = edgelines3d_distance(p.uv);
    if (center < 1e8) {
        float distances[4] = float[4](edgelines3d_distance(places[0]), edgelines3d_distance(places[1]), edgelines3d_distance(places[2]), edgelines3d_distance(places[3]));
        vec3 normal = haylen_post_normal(p.uv);
        float identity = haylen_post_identity(p.uv);
        for (int index = 0; index < 4; ++index) {
            float away = edgelines3d_step(center, distances[index], distances[(index + 2) % 4]);
            edge = max(edge, thresholds.x > 0.0 ? smoothstep(thresholds.x, thresholds.x * 2.0, away) : 0.0);

            // Two surfaces that meet at one distance share the line of one side, and a nearer surface draws the line itself.
            bool farther = distances[index] > center * 1.02;
            bool nearer = distances[index] < center * 0.98;
            if (distances[index] > 1e8 || nearer || (index > 1 && !farther)) {
                continue;
            }
            float turned = 1.0 - dot(normal, haylen_post_normal(places[index]));
            edge = max(edge, thresholds.y > 0.0 ? smoothstep(thresholds.y, thresholds.y * 1.5, turned) : 0.0);
            edge = max(edge, thresholds.w > 0.5 && abs(identity - haylen_post_identity(places[index])) > 0.002 ? 1.0 : 0.0);
        }
        if (shape.y > 0.0) {
            edge *= 1.0 - smoothstep(shape.y * 0.8, shape.y, center);
        }
    }

    float share = edge * line_color.a;
    return vec4(mix(base.rgb, line_color.rgb, share), max(base.a, share));
}

@include_block haylen_post3d_main
@end

@program edgelines3d haylen_post3d_vs edgelines3d_fs
