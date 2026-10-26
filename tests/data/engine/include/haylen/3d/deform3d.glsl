// The deformation of the vertices of a skinned or morphed mesh of 3D, which `haylen/3d/surface3d.glsl` pastes into the vertex stage of every surface shader with `@include_block haylen_deform3d`, so the standard surface, the surfaces of apps, the shadow maps and weighted transparency all bend a mesh alike. With `HAYLEN_MORPH` a vertex moves by the morph targets of its mesh at the weights of its instance, and with `HAYLEN_SKIN` it then bends by the joint palette of its instance, the order of glTF. With `HAYLEN_PRESKINNED`, which the shadow maps take on a device that runs compute programs and reads storage buffers in its vertex stages, a vertex takes the position that the program `preskin3d` bent once in the frame for every shadow map, from the storage buffer of the world, and the normals and tangents of the mesh stay as they are, so only the casters that read neither take it. The palettes and the weights of the instances of a world lie in one image of floats of the world, where the record of each instance names the first of its two directory texels: the first holds the first texels of its palette and its weights in this frame and in the frame before, and the second the first vertex of the instance in the storage buffer of bent positions of the world and the count of its vertices. A palette holds three texels for each joint, the first three rows of its matrix, or for an instance whose skin bends by dual quaternions the real and the dual part of the dual quaternion of each joint and a texel that nothing reads, whose first texel the directory names as a negative number, and the weights lie four to a texel. The skin and the targets of a mesh lie in one image of floats of the mesh, whose first two texels are its header: the first holds the influences of each vertex, 4 or 8, the first texels of the ranges of the entries of each vertex and of the entries, and 1 where an entry moves the normal plus 2 where it moves the tangent, and the second the first texel of the positions of the vertices as the mesh was made, which the mesh keeps on a device that bends them in compute programs. Both images are 1024 texels wide, and a texel is counted along their rows from the first. The block `haylen_deform3d_texels` holds the reads of both images for a vertex by its index, which the program `preskin3d` pastes in too. Without any define, `haylen_deform` leaves the vertex as it is.
@block haylen_deform3d_texels
#if defined(HAYLEN_SKIN) || defined(HAYLEN_MORPH) || defined(HAYLEN_PRESKINNED)
@sample_type haylen_world_deform unfilterable_float
@sample_type haylen_mesh_deform unfilterable_float
@sampler_type haylen_deform_sampler nonfiltering
layout(binding=20) uniform texture2D haylen_world_deform;
layout(binding=21) uniform texture2D haylen_mesh_deform;
layout(binding=10) uniform sampler haylen_deform_sampler;

vec4 haylen_world_texel(int texel) {
    return texelFetch(sampler2D(haylen_world_deform, haylen_deform_sampler), ivec2(texel & 1023, texel >> 10), 0);
}

vec4 haylen_mesh_texel(int texel) {
    return texelFetch(sampler2D(haylen_mesh_deform, haylen_deform_sampler), ivec2(texel & 1023, texel >> 10), 0);
}
#endif

#ifdef HAYLEN_MORPH
// Adds to the vertex at the index the difference of every target that moves it, times the weight of the target from the weights that start at the texel `weights` of the image of the world. The texel of the vertex among the ranges holds the first of its entries and their count, and each entry holds the difference of the position with the target in its fourth number, then the difference of the normal and of the tangent where the mesh has them.
void haylen_morph(vec4 header, int weights, int vertex, inout vec3 position, inout vec3 normal, inout vec3 tangent) {
    int moves = int(header.w);
    bool normals = (moves & 1) != 0;
    bool tangents = (moves & 2) != 0;
    int entry_texels = 1 + (normals ? 1 : 0) + (tangents ? 1 : 0);
    vec4 range = haylen_mesh_texel(int(header.y) + vertex);
    int first = int(range.x);
    int count = int(range.y);
    for (int index = 0; index < count; ++index) {
        int entry = int(header.z) + (first + index) * entry_texels;
        vec4 moved = haylen_mesh_texel(entry);
        int target = int(moved.w);
        float weight = haylen_world_texel(weights + target / 4)[target % 4];
        if (weight != 0.0) {
            position += moved.xyz * weight;
            if (normals) {
                normal += haylen_mesh_texel(entry + 1).xyz * weight;
            }
            if (tangents) {
                tangent += haylen_mesh_texel(entry + (normals ? 2 : 1)).xyz * weight;
            }
        }
    }
}
#endif

#ifdef HAYLEN_SKIN
// Bends the vertex at the index by the matrices of its joints blended by its weights, from the palette that starts at the texel `palette` of the image of the world. The skin of a vertex lies in the image of the mesh after its header as its joints, four to a texel, then its weights, four to a texel, and a normal and a tangent turn by the blended matrix.
void haylen_skin(vec4 header, int palette, int vertex, inout vec3 position, inout vec3 normal, inout vec3 tangent) {
    int groups = int(header.x) / 4;
    int base = 2 + vertex * groups * 2;
    vec4 row0 = vec4(0.0);
    vec4 row1 = vec4(0.0);
    vec4 row2 = vec4(0.0);
    for (int group = 0; group < groups; ++group) {
        vec4 joints = haylen_mesh_texel(base + group);
        vec4 weights = haylen_mesh_texel(base + groups + group);
        for (int place = 0; place < 4; ++place) {
            float weight = weights[place];
            if (weight != 0.0) {
                int first = palette + int(joints[place]) * 3;
                row0 += haylen_world_texel(first) * weight;
                row1 += haylen_world_texel(first + 1) * weight;
                row2 += haylen_world_texel(first + 2) * weight;
            }
        }
    }

    vec4 point = vec4(position, 1.0);
    position = vec3(dot(row0, point), dot(row1, point), dot(row2, point));
    normal = vec3(dot(row0.xyz, normal), dot(row1.xyz, normal), dot(row2.xyz, normal));
    tangent = vec3(dot(row0.xyz, tangent), dot(row1.xyz, tangent), dot(row2.xyz, tangent));
}

// Bends the vertex by the dual quaternions of its joints blended by its weights, each turned to the side of the first so two joints never blend through the long way round, from the palette that starts at the texel `palette`. The blend keeps the volume that blended matrices lose at twisted joints, and a normal and a tangent turn by its rotation.
void haylen_skin_dual(vec4 header, int palette, int vertex, inout vec3 position, inout vec3 normal, inout vec3 tangent) {
    int groups = int(header.x) / 4;
    int base = 2 + vertex * groups * 2;
    vec4 blend_real = vec4(0.0);
    vec4 blend_dual = vec4(0.0);
    vec4 pivot = vec4(0.0);
    for (int group = 0; group < groups; ++group) {
        vec4 joints = haylen_mesh_texel(base + group);
        vec4 weights = haylen_mesh_texel(base + groups + group);
        for (int place = 0; place < 4; ++place) {
            float weight = weights[place];
            if (weight != 0.0) {
                int first = palette + int(joints[place]) * 3;
                vec4 joint_real = haylen_world_texel(first);
                vec4 joint_dual = haylen_world_texel(first + 1);
                if (dot(pivot, pivot) == 0.0) {
                    pivot = joint_real;
                }
                float side = dot(pivot, joint_real) < 0.0 ? -weight : weight;
                blend_real += joint_real * side;
                blend_dual += joint_dual * side;
            }
        }
    }

    float blend_length = length(blend_real);
    blend_real /= blend_length;
    blend_dual /= blend_length;
    vec3 axis = blend_real.xyz;
    vec3 moved = 2.0 * (blend_real.w * blend_dual.xyz - blend_dual.w * axis + cross(axis, blend_dual.xyz));
    position += 2.0 * cross(axis, cross(axis, position) + blend_real.w * position) + moved;
    normal += 2.0 * cross(axis, cross(axis, normal) + blend_real.w * normal);
    tangent += 2.0 * cross(axis, cross(axis, tangent) + blend_real.w * tangent);
}
#endif
@end

@block haylen_deform3d
@include_block haylen_deform3d_texels
#if defined(HAYLEN_PRESKINNED) && defined(HAYLEN_STORAGE_BUFFERS)
// The positions that the program `preskin3d` bent, three floats for each vertex of each deformed instance of the world.
layout(binding=4) readonly buffer haylen_preskinned_positions {
    float haylen_preskinned_floats[];
};
#endif

// Deforms the position, the normal and the tangent of the vertex in the space of its mesh by the weights and the palette of its instance in this frame, or in the frame before for `previous`, which the motion of the G-buffer reads. A preskinned vertex takes its bent position of this frame, since only the shadow maps take it, which draw this frame alone, and a language without storage buffers, where no device bends positions in compute programs, leaves it as it is.
void haylen_deform(bool previous, inout vec3 position, inout vec3 normal, inout vec3 tangent) {
#if defined(HAYLEN_SKIN) || defined(HAYLEN_MORPH)
    vec4 header = haylen_mesh_texel(0);
    vec4 directory = haylen_world_texel(int(haylen_instance_links.x));
#endif
#ifdef HAYLEN_MORPH
    haylen_morph(header, int(previous ? directory.w : directory.z), gl_VertexIndex, position, normal, tangent);
#endif
#ifdef HAYLEN_SKIN
    int palette = int(previous ? directory.y : directory.x);
    if (palette < 0) {
        haylen_skin_dual(header, -palette, gl_VertexIndex, position, normal, tangent);
    } else {
        haylen_skin(header, palette, gl_VertexIndex, position, normal, tangent);
    }
#endif
#if defined(HAYLEN_PRESKINNED) && defined(HAYLEN_STORAGE_BUFFERS)
    int first = (int(haylen_world_texel(int(haylen_instance_links.x) + 1).x) + gl_VertexIndex) * 3;
    position = vec3(haylen_preskinned_floats[first], haylen_preskinned_floats[first + 1], haylen_preskinned_floats[first + 2]);
#endif
}

// The turn that the skin of the instance gives the space of the mesh at the vertex, as a matrix that takes a normal of the mesh as it was made into the bent mesh, which a normal texture baked in object space reads, or the identity for a mesh without a skin. Morph targets move the vertices of a mesh and turn no space.
mat3 haylen_deform_turn(bool previous) {
    vec3 x = vec3(1.0, 0.0, 0.0);
    vec3 y = vec3(0.0, 1.0, 0.0);
    vec3 z = vec3(0.0, 0.0, 1.0);
#ifdef HAYLEN_SKIN
    vec4 header = haylen_mesh_texel(0);
    vec4 directory = haylen_world_texel(int(haylen_instance_links.x));
    int palette = int(previous ? directory.y : directory.x);
    vec3 origin = vec3(0.0);
    vec3 unread = vec3(0.0);
    if (palette < 0) {
        haylen_skin_dual(header, -palette, gl_VertexIndex, origin, x, y);
        haylen_skin_dual(header, -palette, gl_VertexIndex, origin, z, unread);
    } else {
        haylen_skin(header, palette, gl_VertexIndex, origin, x, y);
        haylen_skin(header, palette, gl_VertexIndex, origin, z, unread);
    }
#endif
    return mat3(x, y, z);
}
@end
