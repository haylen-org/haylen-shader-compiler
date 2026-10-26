// The vertex animation of 3D, which moves the vertices of a mesh by the frames of its clips that `graphics3d::VertexAnimation3D` keeps in a texture, so each instance of the mesh plays its own clip at its own time without a skeleton, and instances of one mesh still draw together. A surface shader includes this file after `haylen/3d/surface3d.glsl`, pastes the block `haylen_vertex_animation3d` into its `surface_vertex` with `@include_block haylen_vertex_animation3d` and calls `haylen_vertex_animation(v)` first in its vertex hook. The library takes the uniform block at binding 1 and the texture and the sampler at binding 4, so the surface keeps the bindings 6 and 7 and the textures 0 to 3.
@block haylen_vertex_animation3d
// The smallest corner of the box around every frame with the count of the vertices, 0 for a material without an animation, whose vertices stay as they are, the size of the box with the texels of each vertex of a frame, and each clip as its first frame, its frames, its frames per second and 1 for a clip that loops.
layout(binding=1) uniform vertexanimation3d_clips {
    vec4 vertex_animation_box;
    vec4 vertex_animation_size;
    vec4 vertex_animation_clips[64];
};

// The frames one after another, each vertex as 2 texels or as 3 with tangents, along rows of 2048 texels: the high and the low byte of its place in the box along `x` and `y`, then along `z` with its normal, and then its tangent with 2 bytes that hold nothing.
layout(binding=4) uniform texture2D vertex_animation_frames;
layout(binding=4) uniform sampler vertex_animation_sampler;

vec4 haylen_vertex_animation_texel(int texel) {
    return texelFetch(sampler2D(vertex_animation_frames, vertex_animation_sampler), ivec2(texel & 2047, texel >> 11), 0);
}

// A direction folded into the square of an octahedron, each side in 254 steps of a byte around 127.
vec3 haylen_vertex_animation_direction(vec2 bytes) {
    vec2 square = (bytes * 255.0 - 127.0) / 127.0;
    vec3 direction = vec3(square, 1.0 - abs(square.x) - abs(square.y));
    float fold = max(-direction.z, 0.0);
    direction.x += direction.x >= 0.0 ? -fold : fold;
    direction.y += direction.y >= 0.0 ? -fold : fold;
    return normalize(direction);
}

// Moves a vertex to its place in the clip of its instance, between the two frames around its time. The custom data of the instance gives the seconds that its clip runs ahead of the time of the world, its speed and its clip, counted from 0, and leaves its fourth number to the app.
void haylen_vertex_animation(inout HaylenVertex v) {
    int vertices = int(vertex_animation_box.w);
    if (vertices == 0) {
        return;
    }

    // The clips after the last one hold no frames, so an instance that names one keeps the vertices of its mesh.
    vec4 clip = vertex_animation_clips[clamp(int(v.custom_data.z), 0, 63)];
    int frames = int(clip.y);
    if (frames == 0) {
        return;
    }

    float place = (v.custom_data.x + v.time * v.custom_data.y) * clip.z;
    bool loops = clip.w > 0.5;
    place = loops ? place - floor(place / clip.y) * clip.y : clamp(place, 0.0, clip.y - 1.0);
    int from = min(int(place), frames - 1);
    int to = from + 1 < frames ? from + 1 : (loops ? 0 : from);
    float blend = place - float(from);

    int stride = int(vertex_animation_size.w);
    int first = (int(clip.x) + from) * vertices * stride + gl_VertexIndex * stride;
    int second = (int(clip.x) + to) * vertices * stride + gl_VertexIndex * stride;
    vec4 first_plane = haylen_vertex_animation_texel(first);
    vec4 first_height = haylen_vertex_animation_texel(first + 1);
    vec4 second_plane = haylen_vertex_animation_texel(second);
    vec4 second_height = haylen_vertex_animation_texel(second + 1);

    vec2 steps = vec2(65280.0, 255.0) / 65535.0;
    vec3 share = mix(vec3(dot(first_plane.xy, steps), dot(first_plane.zw, steps), dot(first_height.xy, steps)), vec3(dot(second_plane.xy, steps), dot(second_plane.zw, steps), dot(second_height.xy, steps)), blend);
    v.world_position = (v.model * vec4(vertex_animation_box.xyz + share * vertex_animation_size.xyz, 1.0)).xyz;

#ifdef HAYLEN_NORMAL
    vec3 turned = mix(haylen_vertex_animation_direction(first_height.zw), haylen_vertex_animation_direction(second_height.zw), blend);
    v.world_normal = normalize(v.normal_matrix * turned);
#endif
#ifdef HAYLEN_TANGENT
    if (stride > 2) {
        vec3 along = mix(haylen_vertex_animation_direction(haylen_vertex_animation_texel(first + 2).xy), haylen_vertex_animation_direction(haylen_vertex_animation_texel(second + 2).xy), blend);
        v.world_tangent.xyz = normalize((v.model * vec4(along, 0.0)).xyz);
    }
#endif
}
@end
