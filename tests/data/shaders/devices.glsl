// The programs that need what only some devices have: the functions of subgroups, the views of a pass of two views and the colors of the pass.
@feature grouped DEVICES_GROUPED

@cs groups_cs
@requires subgroups
layout(local_size_x = 64) in;
layout(binding=0) buffer group_values {
    uint total;
    uint values[];
};

void main() {
    uint value = values[gl_GlobalInvocationID.x];
    uint sum = subgroupAdd(value) + subgroupMax(value) - subgroupMin(value);
    if (subgroupAny(value == 0u)) {
        sum = subgroupBroadcastFirst(sum) + gl_SubgroupInvocationID;
    }
    if (subgroupElect()) {
        atomicAdd(total, sum + gl_SubgroupSize);
    }
}
@end

@vs views_vs
@requires multiview
layout(binding=0) uniform views_params {
    mat4 views[2];
};
in vec4 position;
flat out int view;

void main() {
    view = int(gl_ViewIndex);
    gl_Position = views[gl_ViewIndex] * position;
}
@end

@fs views_fs
@requires subgroups feature=grouped
flat in int view;
out vec4 frag_color;

void main() {
    float share = float(view);
#ifdef DEVICES_GROUPED
    share = subgroupAdd(share);
#endif
    frag_color = vec4(share);
}
@end

@program devices_groups groups_cs
@program devices_views views_vs views_fs
@variants devices_views [grouped]
