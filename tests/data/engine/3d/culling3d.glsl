// The programs that cull the copies of the draws of many copies on a device with compute and indirect draws, as `InstanceCulling3D` dispatches them. The program `culling3d_frustum` keeps the copies whose sphere reaches inside the planes of a view or of a cascade of shadows, and `culling3d_occlusion` keeps those of them that no occluder of the view hides, which it asks the depth pyramid of the view. Both write the places of the records they keep one after another and count them in the arguments of the indirect draw. The programs `culling3d_first_level` and `culling3d_level` build the pyramid, as `DepthPyramid3D` lays it out: each number of the first level holds the farthest depth of four by four pixels of the occluders, and each number of a later level the farthest of four by four numbers of the level before.
@block culling3d_task
// The matrix from the world to clip space, the planes that face the inside with their distance, the sphere of the mesh, the size of the view in pixels with the scale and the offset that turn a depth of clip space into a depth of the image, the first place of the task with the count of its copies, the first of the places it writes and the word of its count, and the planes it tests, the levels of the pyramid and 1 when the nearest depth is the largest.
layout(binding=0) uniform culling3d_params {
    mat4 culling_view_projection;
    vec4 culling_planes[6];
    vec4 culling_sphere;
    vec4 culling_screen;
    ivec4 culling_range;
    ivec4 culling_flags;
};

layout(binding=0) readonly buffer culling3d_records {
    float culling_records[];
};

layout(binding=1) readonly buffer culling3d_places {
    uint culling_places[];
};

layout(binding=2) buffer culling3d_kept {
    uint culling_kept[];
};

layout(binding=3) buffer culling3d_arguments {
    uint culling_arguments[];
};

// The numbers of a record of an instance, which `Renderer3D::kInstanceRecordSize` counts in bytes, whose first twelve are the rows of its world matrix.
const int culling_record_size = 36;

vec4 culling_row(int record, int row) {
    int first = record * culling_record_size + row * 4;
    return vec4(culling_records[first], culling_records[first + 1], culling_records[first + 2], culling_records[first + 3]);
}

// The sphere of the copy in the world, whose radius grows with the longest axis of its matrix.
vec4 culling_place(int record) {
    vec4 row0 = culling_row(record, 0);
    vec4 row1 = culling_row(record, 1);
    vec4 row2 = culling_row(record, 2);
    vec4 local = vec4(culling_sphere.xyz, 1.0);
    vec3 axes = row0.xyz * row0.xyz + row1.xyz * row1.xyz + row2.xyz * row2.xyz;
    float scale = sqrt(max(axes.x, max(axes.y, axes.z)));
    return vec4(dot(row0, local), dot(row1, local), dot(row2, local), culling_sphere.w * scale);
}

bool culling_reaches(vec4 sphere) {
    for (int index = 0; index < culling_flags.x; ++index) {
        if (dot(culling_planes[index].xyz, sphere.xyz) + culling_planes[index].w < -sphere.w) {
            return false;
        }
    }

    return true;
}

void culling_keep(uint place) {
    uint kept = atomicAdd(culling_arguments[culling_range.w], 1u);
    culling_kept[culling_range.z + int(kept)] = place;
}
@end

@cs culling3d_frustum_cs
@include_block culling3d_task
layout(local_size_x=64) in;

void main() {
    int copy = int(gl_GlobalInvocationID.x);
    if (copy >= culling_range.y) {
        return;
    }

    uint place = culling_places[culling_range.x + copy];
    if (culling_reaches(culling_place(int(place)))) {
        culling_keep(place);
    }
}
@end

@cs culling3d_occlusion_cs
@include_block culling3d_task
layout(local_size_x=64) in;

layout(binding=4) readonly buffer culling3d_pyramid {
    float culling_pyramid[];
};

float culling_farther(float a, float b) {
    return culling_flags.z != 0 ? min(a, b) : max(a, b);
}

float culling_nearer(float a, float b) {
    return culling_flags.z != 0 ? max(a, b) : min(a, b);
}

// Whether every pixel that the box around the sphere may cover shows an occluder in front of the whole box. A box that reaches behind the camera is always seen. The part of the box on the screen widens by a pixel, since a surface may cover samples of a pixel whose middle it misses, and reads the first level where it spans at most four numbers along each side.
bool culling_hidden(vec4 sphere) {
    vec2 lowest = vec2(1e30);
    vec2 highest = vec2(-1e30);
    float nearest = culling_flags.z != 0 ? 0.0 : 1.0;
    for (int corner = 0; corner < 8; ++corner) {
        vec3 side = vec3((corner & 1) != 0 ? 1.0 : -1.0, (corner & 2) != 0 ? 1.0 : -1.0, (corner & 4) != 0 ? 1.0 : -1.0);
        vec4 clip = culling_view_projection * vec4(sphere.xyz + side * sphere.w, 1.0);
        if (clip.w <= 1e-5) {
            return false;
        }

        vec3 point = clip.xyz / clip.w;
        vec2 pixel = vec2(point.x * 0.5 + 0.5, 0.5 - point.y * 0.5) * culling_screen.xy;
        lowest = min(lowest, pixel);
        highest = max(highest, pixel);
        nearest = culling_nearer(nearest, point.z * culling_screen.z + culling_screen.w);
    }

    ivec2 size = ivec2(culling_screen.xy);
    ivec2 first = ivec2(clamp(floor(lowest) - 1.0, vec2(0.0), culling_screen.xy - 1.0));
    ivec2 last = ivec2(clamp(floor(highest) + 1.0, vec2(0.0), culling_screen.xy - 1.0));
    int offset = 0;
    ivec2 from = first / 4;
    ivec2 to = last / 4;
    size = (size + 3) / 4;
    for (int level = 1; level < culling_flags.y; ++level) {
        if (to.x - from.x < 4 && to.y - from.y < 4) {
            break;
        }

        offset += size.x * size.y;
        from = from / 4;
        to = to / 4;
        size = (size + 3) / 4;
    }

    float farthest = culling_flags.z != 0 ? 1.0 : 0.0;
    for (int row = from.y; row <= to.y; ++row) {
        for (int column = from.x; column <= to.x; ++column) {
            farthest = culling_farther(farthest, culling_pyramid[offset + row * size.x + column]);
        }
    }

    return culling_flags.z != 0 ? farthest > nearest : farthest < nearest;
}

void main() {
    int copy = int(gl_GlobalInvocationID.x);
    if (copy >= culling_range.y) {
        return;
    }

    uint place = culling_places[culling_range.x + copy];
    vec4 sphere = culling_place(int(place));
    if (culling_reaches(sphere) && !culling_hidden(sphere)) {
        culling_keep(place);
    }
}
@end

@block culling3d_levels
// The size of the level or of the image that a level reads with the first of its numbers in the pyramid, and the size of the level it writes with the first of its numbers, and 1 when the nearest depth is the largest.
layout(binding=0) uniform culling3d_level_params {
    ivec4 level_source;
    ivec4 level_target;
};

layout(binding=0) buffer culling3d_pyramid_levels {
    float level_depths[];
};

float level_farther(float a, float b) {
    return level_target.w != 0 ? min(a, b) : max(a, b);
}
@end

@cs culling3d_first_level_cs
@include_block culling3d_levels
layout(local_size_x=8, local_size_y=8) in;

@sample_type occluder_depth depth
@sampler_type occluder_sampler nonfiltering
layout(binding=0) uniform texture2D occluder_depth;
layout(binding=0) uniform sampler occluder_sampler;

void main() {
    ivec2 at = ivec2(gl_GlobalInvocationID.xy);
    if (at.x >= level_target.x || at.y >= level_target.y) {
        return;
    }

    float farthest = level_target.w != 0 ? 1.0 : 0.0;
    for (int index = 0; index < 16; ++index) {
        ivec2 pixel = min(at * 4 + ivec2(index % 4, index / 4), level_source.xy - 1);
        farthest = level_farther(farthest, texelFetch(sampler2D(occluder_depth, occluder_sampler), pixel, 0).r);
    }

    level_depths[level_target.z + at.y * level_target.x + at.x] = farthest;
}
@end

@cs culling3d_level_cs
@include_block culling3d_levels
layout(local_size_x=8, local_size_y=8) in;

void main() {
    ivec2 at = ivec2(gl_GlobalInvocationID.xy);
    if (at.x >= level_target.x || at.y >= level_target.y) {
        return;
    }

    float farthest = level_target.w != 0 ? 1.0 : 0.0;
    for (int index = 0; index < 16; ++index) {
        ivec2 source = min(at * 4 + ivec2(index % 4, index / 4), level_source.xy - 1);
        farthest = level_farther(farthest, level_depths[level_source.z + source.y * level_source.x + source.x]);
    }

    level_depths[level_target.z + at.y * level_target.x + at.x] = farthest;
}
@end

@program culling3d_frustum culling3d_frustum_cs
@program culling3d_occlusion culling3d_occlusion_cs
@program culling3d_first_level culling3d_first_level_cs
@program culling3d_level culling3d_level_cs
