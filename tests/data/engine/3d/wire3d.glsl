// The wireframe of a material of 3D on the surface contract of `haylen/3d/surface3d.glsl`: smooth lines of one color along the edges of the triangles of its mesh, as wide in points of the screen at every distance, found from the barycentric coordinates that `MeshTools3D::addBarycentrics` gives the mesh, so no line needs geometry of its own. The renderer draws it over each surface whose material has a wireframe, or in its place, blended over what lies behind it.
@include haylen/3d/surface3d.glsl

@block surface_vertex
// The width of the lines in points of the screen.
layout(binding=6) uniform wire3d_shape {
    vec4 wire_shape;
};

void haylen_vertex(inout HaylenVertex v) {
    // The block of the view holds the pixels of a point, which only the vertex stage reads.
    v.custom0.x = wire_shape.x * haylen_view_pixels.z;

    // The lines keep their color on a tinted instance, whose alpha still fades them with the surface.
    v.tint.rgb = vec3(1.0);
}
@end

@block surface_fragment
// The color of the lines in linear light with its alpha, and the start of the fade of the surface in meters with 1 over the meters that the fade takes, 0 without a fade.
layout(binding=7) uniform wire3d_look {
    vec4 wire_color;
    vec4 wire_fade;
};

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    // Each coordinate falls to 0 on its edge, so over the length of its slope on the screen it counts the pixels to that edge.
    vec3 slope_x = dFdx(f.barycentric);
    vec3 slope_y = dFdy(f.barycentric);
    vec3 slopes = max(sqrt(slope_x * slope_x + slope_y * slope_y), vec3(1e-6));
    vec3 pixels = f.barycentric / slopes;
    float nearest = min(min(pixels.x, pixels.y), pixels.z);

    // Half of the line lies on each side of its edge and fades over one pixel, and a line thinner than a pixel keeps the width of one and draws fainter.
    float width = f.custom0.x;
    float line = clamp(max(width, 1.0) * 0.5 + 0.5 - nearest, 0.0, 1.0) * min(width, 1.0);

    s.base_color = wire_color.rgb;
    s.roughness = 1.0;
    s.alpha = wire_color.a * line;
    if (wire_fade.y != 0.0) {
        s.alpha *= clamp(1.0 - (length(haylen_draw_eye - f.world_position) - wire_fade.x) * wire_fade.y, 0.0, 1.0);
    }
}
@end

// The lines draw unlit and blended in the views alone, on skinned and morphed characters too, and leave the depth, the G-buffer and the shadows to the surface.
@variants surface3d (barycentric) [logdepth] [skin] [morph]
@variants surface3d (additive) (barycentric) [logdepth] [skin] [morph]
@variants surface3d (stereo) (barycentric) [logdepth] [skin] [morph]
@variants surface3d (stereo) (additive) (barycentric) [logdepth] [skin] [morph]
