// The bend of a mesh along a curve in the vertex stage, which a surface shader pastes into its `surface_vertex` block with `@include_block haylen_bend3d`: the block of the curve, which `Bend3D` of C++ and `graphics3d.setBend` of Lua write into a material, takes the binding 1, so the surface keeps the bindings 6 and 7 for blocks of its own, and `haylen_bend` lays each vertex onto the curve as the bend of the mesh tools does.
@block haylen_bend3d
// The place of the mesh along the curve: the height along z of its front, the meters of the curve for each meter of the mesh, the distance along the curve where the front lies and the length of the curve, then the first three of the frame before with 1 in the fourth number for a closed curve. The points and the turns of the frames follow, spread evenly by the distance along the curve, each turn a quaternion that takes x, y and -z of the mesh to the binormal, the normal and the tangent of the curve.
layout(binding=1) uniform bend3d_curve {
    vec4 bend_place;
    vec4 bend_before;
    vec4 bend_points[64];
    vec4 bend_turns[64];
};

vec3 haylen_bend_turn(vec4 turn, vec3 value) {
    return value + 2.0 * cross(turn.xyz, cross(turn.xyz, value) + turn.w * value);
}

// Lays the vertex onto the curve in the space of its mesh, from its position as the mesh was made, and the world matrix of its instance places the curve. The first number of the custom data of the instance moves it that many meters along the curve, so the instances of one material share a curve. A closed curve goes around again past its end, and past the ends of an open one the mesh goes on straight.
void haylen_bend(inout HaylenVertex v) {
    vec3 place = v.previous ? bend_before.xyz : bend_place.xyz;
    float curve_length = max(bend_place.w, 1e-6);
    float along = place.z + (place.x - v.object_position.z) * place.y + v.custom_data.x;
    if (bend_before.w > 0.5) {
        along -= floor(along / curve_length) * curve_length;
    }

    float inside = clamp(along, 0.0, curve_length);
    float frame = inside / curve_length * 63.0;
    int first = min(int(frame), 62);
    float blend = frame - float(first);
    vec4 first_turn = bend_turns[first];
    vec4 second_turn = bend_turns[first + 1];
    vec4 turn = normalize(mix(first_turn, second_turn, blend));

    // The point runs through both frames along their tangents, so a round curve stays round between two frames.
    float reach = curve_length / 63.0;
    vec3 leaving = haylen_bend_turn(first_turn, vec3(0.0, 0.0, -reach));
    vec3 arriving = haylen_bend_turn(second_turn, vec3(0.0, 0.0, -reach));
    float square = blend * blend;
    float cube = square * blend;
    vec3 point = bend_points[first].xyz * (2.0 * cube - 3.0 * square + 1.0) + leaving * (cube - 2.0 * square + blend) + bend_points[first + 1].xyz * (3.0 * square - 2.0 * cube) + arriving * (cube - square);

    vec3 bent = point + haylen_bend_turn(turn, vec3(v.object_position.xy, inside - along));
    v.world_position = (v.model * vec4(bent, 1.0)).xyz;
#ifdef HAYLEN_NORMAL
    v.world_normal = normalize(v.normal_matrix * haylen_bend_turn(turn, normal));
#endif
#ifdef HAYLEN_TANGENT
    v.world_tangent.xyz = normalize((v.model * vec4(haylen_bend_turn(turn, tangent.xyz), 0.0)).xyz);
#endif
}
@end
