// The surface of the plinth of the 3D stage of the test project: the color of its material on the top with lines every meter and darker lines every 5 meters, which tell scale and motion, and a darker side, on the surface contract of the engine.
@include haylen/3d/surface3d.glsl

@block surface_vertex
void haylen_vertex(inout HaylenVertex v) {
}
@end

@block surface_fragment
// How much darker the lines of 1 meter and of 5 meters are than the top, how wide they are in meters, and how much darker the sides are.
const float ground_line = 0.08;
const float ground_major = 0.14;
const float ground_width = 0.02;
const float ground_side = 0.55;

// The share of the lines every `spacing` meters that covers the point, fading over one pixel at their edges and fading out where they would come closer than a few pixels apart.
float ground_lines(vec2 point, float spacing) {
    vec2 cell = point / spacing;
    vec2 pixel = max(fwidth(cell), vec2(1.0e-5));
    vec2 distance = abs(fract(cell - 0.5) - 0.5) / pixel;
    vec2 half_width = vec2(ground_width / spacing) / pixel * 0.5;
    vec2 cover = clamp(half_width + 0.5 - distance, 0.0, 1.0);
    float line = max(cover.x, cover.y);
    float crowd = max(pixel.x, pixel.y) * 8.0;
    return line * clamp(1.0 - crowd, 0.0, 1.0);
}

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    float top = smoothstep(0.6, 0.9, s.normal.y);
    vec2 point = f.world_position.xz;
    float minor = ground_lines(point, 1.0) * ground_line;
    float major = ground_lines(point, 5.0) * ground_major;
    float shade = 1.0 - max(minor, major) * top;
    s.base_color *= shade * mix(ground_side, 1.0, top);
}
@end

// The plinth reads the normals of its mesh alone, in the views, the G-buffer and the shadow maps, and takes the shadows of every filter, the soft ones of PCSS and the moments of the variance filters included.
@variants surface3d (lit) (normal) [shadows|shadows pcss|shadows moments|shadows pcss moments] [occlusion] [logdepth]
@variants surface3d (gbuffer) (normal) [motion] [logdepth]
@variants surface3d (caster)
