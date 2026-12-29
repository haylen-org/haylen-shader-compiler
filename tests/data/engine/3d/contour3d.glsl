// The contour of a material of 3D on the surface contract of `haylen/3d/surface3d.glsl`: the back faces of its mesh in one flat color, moved out along the normals of the mesh, so a line of an even width shows behind every silhouette of the surface and every edge of it that stands before another part, as the ink of a drawing does. The renderer draws it for each surface whose material has a contour, with the front faces of the mesh turned around, and gives it the normals of `MeshData3D::makeContourNormals` where the hard edges of the mesh would tear the line open.
@include haylen/3d/surface3d.glsl

@block surface_vertex
// The width of the line, whether it holds points of the screen, 1, or meters of the mesh, 0, and whether the alpha of the vertex colors thins it, which a masked surface reads for its cut instead.
layout(binding=6) uniform contour3d_shape {
    vec4 contour_shape;
};

void haylen_vertex(inout HaylenVertex v) {
    float width = contour_shape.x * (contour_shape.z > 0.5 ? clamp(v.color.a, 0.0, 1.0) : 1.0);
    if (contour_shape.y > 0.5) {
        // The meters that a point of the screen spans at the distance of the vertex: the w of clip space grows with the distance, and the row of the matrix that gives the height on the screen holds the scale of the projection.
        mat4 clip = v.previous ? haylen_previous_view_projection : haylen_view_projection;
        vec4 up_row = vec4(clip[0][1], clip[1][1], clip[2][1], clip[3][1]);
        vec4 w_row = vec4(clip[0][3], clip[1][3], clip[2][3], clip[3][3]);
        width *= 2.0 * max(dot(w_row, vec4(v.world_position, 1.0)), 0.0) * haylen_view_pixels.z / max(length(up_row.xyz) * haylen_view_pixels.y, 1e-6);
    } else {
        width *= haylen_instance_scale(v.model);
    }
    v.world_position += v.world_normal * width;

    // The line keeps its color on a tinted instance, whose alpha still cuts it with the surface.
    v.tint.rgb = vec3(1.0);
}
@end

@block surface_fragment
// The color of the line in linear light, the alpha of the base color of the surface with the start of its fade in meters and 1 over the meters that the fade takes, 0 without a fade, and the two rows that turn the texture coordinates of the base color texture, the second with the set of coordinates it reads.
layout(binding=7) uniform contour3d_look {
    vec4 contour_color;
    vec4 contour_cut;
    vec4 contour_transform[2];
};

// The base color texture of the surface, whose alpha cuts the line where it cuts a masked or a hashed surface.
layout(binding=0) uniform texture2D contour_texture;
layout(binding=0) uniform sampler contour_sampler;

void haylen_surface(HaylenFragment f, inout HaylenSurface s) {
    s.base_color = contour_color.rgb;
    s.roughness = 1.0;

    // The pass sees the back faces as front faces, so the normal of the mesh points away from the eye.
    s.normal = -f.face_normal;
#ifdef HAYLEN_MASK
    s.alpha = contour_cut.x * f.color.a;
#ifdef HAYLEN_UV
    vec2 place = contour_transform[1].w > 0.5 ? f.uv1 : f.uv;
    vec2 turned = vec2(dot(contour_transform[0].xy, place), dot(contour_transform[1].xy, place)) + vec2(contour_transform[0].z, contour_transform[1].z);
    s.alpha *= texture(sampler2D(contour_texture, contour_sampler), turned).a;
#endif
    if (contour_cut.z != 0.0) {
        s.alpha *= clamp(1.0 - (length(haylen_draw_eye - f.world_position) - contour_cut.y) * contour_cut.z, 0.0, 1.0);
    }
#endif
}
@end

// A contour draws unlit in the views and in their G-buffer, with the cut of a masked surface, on skinned and morphed characters too, and casts no shadow.
@variants surface3d (normal) [mask|uv mask] [color] [logdepth] [skin] [morph]
@variants surface3d (gbuffer) (normal) [mask|uv mask] [color] [motion] [logdepth] [skin] [morph]
@variants surface3d (stereo) (normal) [mask|uv mask] [color] [logdepth] [skin] [morph]
@variants surface3d (stereo) (gbuffer) (normal) [mask|uv mask] [color] [motion] [logdepth] [skin] [morph]
