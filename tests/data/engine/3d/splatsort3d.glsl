// The programs around the sort of the splats of a cloud of 3D on a device with compute, from the farthest to the nearest, as `SplatOrder3D` orders them on the CPU. The program `splatsort3d_keys` gives each splat a key of 16 bits from the logarithm of its distance from the eye, 0 for the farthest, and the last key to a splat outside the view, and `graphics::GpuAlgorithms` sorts the splats by their keys. The program `splatsort3d_write` writes the splat of each place into the image that the vertex stage of `splat3d` reads, below 0 past the splats in the view, and `splatsort3d_finish` writes the arguments of the draw of those places alone.
@block splatsort3d_params
// The splats of the cloud.
layout(binding=0) uniform splatsort3d_pass {
    ivec4 sort_counts;
};
@end

@cs splatsort3d_keys_cs
@include_block splatsort3d_params
layout(local_size_x=128) in;

// The planes of the view in the space of the cloud, which point into the view, the matrix of the cloud into the world by its rows with the eye of the view, and the distance of the farthest key with the steps of the keys for each octave of distance and the shortest distance that a key tells apart.
layout(binding=1) uniform splatsort3d_sight {
    vec4 sort_planes[6];
    vec4 sort_rows[3];
    vec4 sort_eye;
    vec4 sort_range;
};

@sample_type sort_centers unfilterable_float
@sampler_type sort_centers_sampler nonfiltering
layout(binding=0) uniform texture2D sort_centers;
layout(binding=0) uniform sampler sort_centers_sampler;

layout(binding=0) buffer splatsort3d_order {
    uint sort_order_keys[];
};

layout(binding=1) buffer splatsort3d_splats {
    uint sort_splats[];
};

void main() {
    int splat = int(gl_GlobalInvocationID.x) + int(gl_GlobalInvocationID.y) * 1048576;
    if (splat >= sort_counts.x) {
        return;
    }

    vec4 center = texelFetch(sampler2D(sort_centers, sort_centers_sampler), ivec2(splat & 2047, splat >> 11), 0);
    vec4 point = vec4(center.xyz, 1.0);
    uint key = 65535u;
    bool seen = true;
    for (int plane = 0; plane < 6; ++plane) {
        seen = seen && dot(sort_planes[plane], point) >= -center.w;
    }

    if (seen) {
        vec3 world = vec3(dot(sort_rows[0], point), dot(sort_rows[1], point), dot(sort_rows[2], point));
        float range = max(length(world - sort_eye.xyz), sort_range.z);
        key = uint(clamp((sort_range.x - log2(range)) * sort_range.y, 0.0, 65534.0));
    }

    sort_order_keys[splat] = key;
    sort_splats[splat] = uint(splat);
}
@end

@cs splatsort3d_write_cs
@include_block splatsort3d_params
layout(local_size_x=16, local_size_y=8) in;

layout(binding=0) readonly buffer splatsort3d_order {
    uint sort_order_keys[];
};

layout(binding=1) readonly buffer splatsort3d_splats {
    uint sort_splats[];
};

layout(binding=0, r32f) uniform writeonly image2D sort_order;

void main() {
    ivec2 texel = ivec2(gl_GlobalInvocationID.xy);
    int place = texel.x + texel.y * 2048;
    if (place >= sort_counts.x) {
        imageStore(sort_order, texel, vec4(-1.0, 0.0, 0.0, 0.0));
        return;
    }

    float splat = sort_order_keys[place] == 65535u ? -1.0 : float(sort_splats[place]);
    imageStore(sort_order, texel, vec4(splat, 0.0, 0.0, 0.0));
}
@end

@cs splatsort3d_finish_cs
@include_block splatsort3d_params
layout(local_size_x=1) in;

layout(binding=0) readonly buffer splatsort3d_order {
    uint sort_order_keys[];
};

layout(binding=1) buffer splatsort3d_arguments {
    uint sort_arguments[];
};

// The splats outside the view lie past the ones in it, so a search by halves finds the first one, and the draw takes an instance of the shared indices for each 128 places before it.
void main() {
    int low = 0;
    int high = sort_counts.x;
    while (low < high) {
        int middle = (low + high) / 2;
        if (sort_order_keys[middle] == 65535u) {
            high = middle;
        } else {
            low = middle + 1;
        }
    }

    sort_arguments[0] = 768u;
    sort_arguments[1] = uint((low + 127) / 128);
    sort_arguments[2] = 0u;
    sort_arguments[3] = 0u;
    sort_arguments[4] = 0u;
}
@end

@program splatsort3d_keys splatsort3d_keys_cs
@program splatsort3d_write splatsort3d_write_cs
@program splatsort3d_finish splatsort3d_finish_cs
