// The billboards of 3D: flat things of the world, such as sprites, signs and names over the head of a character, that turn toward the camera on their own. A surface shader of `haylen/3d/surface3d.glsl` pastes the block `haylen_billboard3d` into its vertex block and calls `haylen_billboard` from its hook.
@block haylen_billboard3d
// The meters that a point of the screen covers at the depth of a point of the world, so a size in points holds at any distance. The scale of the projection along the up axis of the camera gives the height of the view there.
float haylen_point_meters(vec3 world_position, vec3 up) {
    vec4 clip = haylen_view_projection * vec4(world_position, 1.0);
    vec4 above = haylen_view_projection * vec4(up, 0.0);
    return 2.0 * abs(clip.w) * haylen_view_pixels.z / max(haylen_view_pixels.y * length(above.xy), 1e-6);
}

// How far a flat thing leans to the side, as the cosine and the sine of the angle between its right axis and the level line across the way it faces, so a thing that only turns away or looks up or down leans none. A thing that lies flat has no level line and leans none.
vec2 haylen_billboard_lean(vec3 right, vec3 up) {
    vec3 normal = cross(right, up);
    vec3 level = vec3(normal.z, 0.0, -normal.x);
    float size = length(level);
    return size > 1e-4 ? vec2(dot(right, level), -dot(up, level)) / size : vec2(1.0, 0.0);
}

// Places a vertex of a flat mesh that lies on the plane of `x` and `y` of its space, around the origin of its instance, and turns its normal with it. The facing is 0 for a mesh that stays as its instance turns it, which without a screen size may leave its plane, 1 for one that faces the camera from every side and leans to the side as its instance does, and 2 for one that turns around the y axis of its instance alone, as a tree or a beam does. With a screen size, one unit of the mesh is a point of the screen at any distance. An instance that mirrors its mesh shows it from right to left, with the winding of a mirrored mesh.
void haylen_billboard(inout HaylenVertex v, float facing, bool screen_size) {
    if (facing < 0.5 && !screen_size) {
        return;
    }

    vec3 center = v.model[3].xyz;
    vec2 size = vec2(length(v.model[0].xyz), length(v.model[1].xyz));
    size.x = determinant(mat3(v.model)) < 0.0 ? -size.x : size.x;
    vec3 right = size.x != 0.0 ? v.model[0].xyz / size.x : vec3(1.0, 0.0, 0.0);
    vec3 up = size.y > 0.0 ? v.model[1].xyz / size.y : vec3(0.0, 1.0, 0.0);
    if (facing > 1.5) {
        vec3 across = cross(up, v.eye - center);
        right = dot(across, across) > 1e-8 ? normalize(across) : right;
    } else if (facing > 0.5) {
        vec2 lean = haylen_billboard_lean(right, up);
        right = v.right * lean.x + v.up * lean.y;
        up = v.up * lean.x - v.right * lean.y;
    }

    vec2 corner = v.object_position.xy * size * (screen_size ? haylen_point_meters(center, v.up) : 1.0);
    v.world_position = center + right * corner.x + up * corner.y;
    v.world_normal = cross(right, up);
}
@end
