// Particles that compute stages move, sort and count in storage buffers, and a render program that draws them from the buffer.
@block particle_buffer
struct Particle {
    vec4 place;
    vec4 speed;
};
@end

@cs step_cs
@include_block particle_buffer
layout(local_size_x = 64) in;
layout(binding=0) uniform step_params {
    vec4 gravity;
    float seconds;
    int alive;
};
layout(binding=0) buffer particle_places {
    vec4 places[];
};
layout(binding=1) readonly buffer particle_speeds {
    float drag;
    vec4 speeds[];
};
layout(binding=2) writeonly buffer particle_colors {
    vec4 colors[];
};
layout(binding=3) buffer particle_counts {
    uint moved;
    uint flags;
    int lowest;
    uint highest;
    uint owner;
};

void main() {
    uint index = gl_GlobalInvocationID.x;
    if (index >= uint(alive)) {
        return;
    }
    Particle particle = Particle(places[index], speeds[index] * drag + gravity * seconds);
    particle.place.xyz += particle.speed.xyz * seconds;
    places[index] = particle.place;
    colors[index] = unpackUnorm4x8(packUnorm4x8(vec4(particle.speed.xyz * 0.5 + 0.5, 1.0)));
    atomicAdd(moved, 1u);
    atomicOr(flags, 1u << (index & 31u));
    atomicMin(lowest, int(particle.place.y));
    atomicMax(highest, index);
    atomicCompSwap(owner, 0u, index);
}
@end

@cs sort_cs
layout(local_size_x = 8, local_size_y = 4) in;
layout(binding=0) buffer sort_keys {
    uint keys[];
};
shared uint kept[32];
shared uint total;

void main() {
    uint local = gl_LocalInvocationIndex;
    uint start = (gl_WorkGroupID.x + gl_WorkGroupID.y * 16u) * 32u;
    kept[local] = keys[start + local];
    if (local == 0u) {
        total = 0u;
    }
    barrier();
    for (uint size = 1u; size < 32u; size <<= 1u) {
        uint other = local ^ size;
        uint mine = kept[local];
        uint theirs = kept[other];
        barrier();
        kept[local] = local < other ? min(mine, theirs) : max(mine, theirs);
        barrier();
    }
    atomicAdd(total, kept[local]);
    barrier();
    keys[start + local] = kept[local] + total + gl_LocalInvocationID.y;
}
@end

@vs particle_vs
in vec2 corner;
out vec4 color;
#ifdef HAYLEN_STORAGE_BUFFERS
layout(binding=0) readonly buffer particle_places {
    vec4 places[];
};
layout(binding=1) readonly buffer particle_colors {
    vec4 colors[];
};
#else
@sample_type particle_texture unfilterable_float
@sampler_type particle_sampler nonfiltering
layout(binding=0) uniform texture2D particle_texture;
layout(binding=0) uniform sampler particle_sampler;
#endif

void main() {
#ifdef HAYLEN_STORAGE_BUFFERS
    vec4 place = places[gl_InstanceIndex];
    color = colors[gl_InstanceIndex];
#else
    vec4 place = texelFetch(sampler2D(particle_texture, particle_sampler), ivec2(gl_InstanceIndex, 0), 0);
    color = texelFetch(sampler2D(particle_texture, particle_sampler), ivec2(gl_InstanceIndex, 1), 0);
#endif
    gl_Position = vec4(place.xyz + vec3(corner * place.w, 0.0), 1.0);
}
@end

@fs particle_fs
in vec4 color;
out vec4 frag_color;

void main() {
    frag_color = color;
}
@end

@program particles_step step_cs
@program particles_sort sort_cs
@program particles_draw particle_vs particle_fs
