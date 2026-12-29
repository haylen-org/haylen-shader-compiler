// A 3D view in square cells of one color, as the art of pixels, whose cells darken along the edges of depth and brighten along the edges of the shapes that face the camera.
@include haylen/3d/post3d.glsl

@fs pixelation3d_fs
@include_block haylen_post3d_fragment
@include_block haylen_post3d_depth
@include_block haylen_post3d_normals

// The side of a cell in points, how much an edge of depth darkens its cell and how much an edge of the normals brightens it.
layout(binding=2) uniform pixelation3d_params {
    vec4 cells;
};

float pixelation3d_distance(vec2 place) {
    return haylen_post_surface(place) ? haylen_post_distance(place) : 1e9;
}

vec4 haylen_post(HaylenPost p) {
    float side = max(floor(cells.x * haylen_post_points() + 0.5), 1.0);
    vec2 center = (floor(haylen_post_image_pixel(p.pixel) / side) + 0.5) * side - haylen_post_image_place.xy;
    vec2 place = clamp(center * haylen_post_size.zw, vec2(0.0), vec2(1.0));
    vec4 color = haylen_post_read(place);
    float here = pixelation3d_distance(place);
    if (here > 1e8 || (cells.y <= 0.0 && cells.z <= 0.0)) {
        return color;
    }

    vec2 reach = side * haylen_post_size.zw;
    vec2 places[4] = vec2[4](place + vec2(reach.x, 0.0), place + vec2(0.0, reach.y), place - vec2(reach.x, 0.0), place - vec2(0.0, reach.y));
    vec3 normal = haylen_post_normal(place);
    float outline = 0.0;
    float crease = 0.0;
    for (int index = 0; index < 4; ++index) {
        float beside = pixelation3d_distance(places[index]);
        outline = max(outline, step(here * 1.1, beside));
        if (abs(beside - here) < here * 0.05) {
            // Of the two cells of a crease, the one that faces the light of the top right takes the highlight, so the line stays one cell wide.
            vec3 other = haylen_post_normal(places[index]);
            float faces = dot(normal - other, vec3(1.0));
            crease = max(crease, faces > 0.0 ? smoothstep(0.2, 0.5, 1.0 - dot(normal, other)) : 0.0);
        }
    }
    float change = outline > 0.0 ? 1.0 - cells.y * outline : 1.0 + cells.z * crease;
    return vec4(color.rgb * change, color.a);
}

@include_block haylen_post3d_main
@end

@program pixelation3d haylen_post3d_vs pixelation3d_fs
