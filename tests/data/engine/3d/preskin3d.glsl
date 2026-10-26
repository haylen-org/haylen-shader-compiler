// The program that bends the vertices of a deformed instance of a 3D world that casts shadows in a frame where its pose changed, once for every shadow map that it casts into, on a device that runs compute programs and reads storage buffers in its vertex stages, as `haylen/3d/deform3d.glsl` describes. Each invocation takes a vertex of the mesh at its position as the mesh was made, moves it by the morph targets of the mesh at the weights of the instance, bends it by the joint palette of the instance, by matrices or by dual quaternions, and writes it into the storage buffer of bent positions of the world, three floats for each vertex from the first vertex of the instance, which its second directory texel names with the count of its vertices.
@include haylen/3d/deform3d.glsl

@cs preskin3d_cs
#define HAYLEN_SKIN
#define HAYLEN_MORPH
@include_block haylen_deform3d_texels
layout(local_size_x=64) in;

// The first directory texel of the instance in its first number.
layout(binding=0) uniform preskin3d_params {
    ivec4 preskin_instance;
};

layout(binding=0) buffer preskin3d_positions {
    float preskin_positions[];
};

void main() {
    int vertex = int(gl_GlobalInvocationID.x);
    int directory_texel = preskin_instance.x;
    vec4 placed = haylen_world_texel(directory_texel + 1);
    if (vertex >= int(placed.y)) {
        return;
    }

    vec4 header = haylen_mesh_texel(0);
    vec4 directory = haylen_world_texel(directory_texel);
    vec3 position = haylen_mesh_texel(int(haylen_mesh_texel(1).x) + vertex).xyz;
    vec3 normal = vec3(0.0);
    vec3 tangent = vec3(0.0);

    // A mesh without morph targets has no ranges of entries, and a mesh without a skin has no influences.
    if (header.y > 0.0) {
        haylen_morph(header, int(directory.z), vertex, position, normal, tangent);
    }

    int palette = int(directory.x);
    if (header.x > 0.0 && palette < 0) {
        haylen_skin_dual(header, -palette, vertex, position, normal, tangent);
    } else if (header.x > 0.0) {
        haylen_skin(header, palette, vertex, position, normal, tangent);
    }

    int first = (int(placed.x) + vertex) * 3;
    preskin_positions[first] = position.x;
    preskin_positions[first + 1] = position.y;
    preskin_positions[first + 2] = position.z;
}
@end

@program preskin3d preskin3d_cs
