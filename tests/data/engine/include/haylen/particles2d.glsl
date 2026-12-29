// The particles of 2D that an emitter simulates on the GPU, which the kernels of the engine and the kernels of the modules of plugins include. The block `particles2d_record` declares the record of a particle, and the block `particles2d_module` declares what the kernel of a module reads and writes: the particles of its emitter, which hold the live particles from the first record on in the order they were born, the count of the live particles in the first word of the state, and the step of the update. A module kernel runs in workgroups of 128 invocations, one invocation for each particle, and reads and writes the particles with `particles2d_load` and `particles2d_store`, as `docs/2d/particles.md` describes.
@block particles2d_record
// A particle: its position, in the units of the world or relative to the emitter for an emitter in local space, its velocity in units per second, its age and its lifetime in seconds, its sizes at birth and at the end of its life, its rotation and its spin in radians, its radial and tangential accelerations, its tint as four bytes of red, green, blue and alpha from the lowest byte, the aspect of its width, the frame it starts on, and its flags, where the first bit marks a particle that stuck, the second one a particle that hit something in this step and the second byte counts the points of its trail.
struct Particle2D {
    vec2 position;
    vec2 velocity;
    float age;
    float lifetime;
    float start_size;
    float end_size;
    float rotation;
    float spin;
    float radial;
    float tangential;
    uint tint;
    float aspect;
    uint frame;
    uint flags;
};

// A particle lies in four words of four in a buffer of particles, in the order of its fields, with every float as its bits.
Particle2D particles2d_unpack(uvec4 first, uvec4 second, uvec4 third, uvec4 fourth) {
    Particle2D particle;
    particle.position = uintBitsToFloat(first.xy);
    particle.velocity = uintBitsToFloat(first.zw);
    particle.age = uintBitsToFloat(second.x);
    particle.lifetime = uintBitsToFloat(second.y);
    particle.start_size = uintBitsToFloat(second.z);
    particle.end_size = uintBitsToFloat(second.w);
    particle.rotation = uintBitsToFloat(third.x);
    particle.spin = uintBitsToFloat(third.y);
    particle.radial = uintBitsToFloat(third.z);
    particle.tangential = uintBitsToFloat(third.w);
    particle.tint = fourth.x;
    particle.aspect = uintBitsToFloat(fourth.y);
    particle.frame = fourth.z;
    particle.flags = fourth.w;
    return particle;
}

// The words of the part of a particle, from 0 to 3, as `particles2d_unpack` reads them.
uvec4 particles2d_part(Particle2D particle, int part) {
    if (part == 0) {
        return uvec4(floatBitsToUint(particle.position), floatBitsToUint(particle.velocity));
    }

    if (part == 1) {
        return floatBitsToUint(vec4(particle.age, particle.lifetime, particle.start_size, particle.end_size));
    }

    if (part == 2) {
        return floatBitsToUint(vec4(particle.rotation, particle.spin, particle.radial, particle.tangential));
    }

    return uvec4(particle.tint, floatBitsToUint(particle.aspect), particle.frame, particle.flags);
}
@end

@block particles2d_module
@include_block particles2d_record

// The seconds of the update and the position of the emitter in the space of its particles, which is the origin for an emitter in local space.
layout(binding=0) uniform particles2d_step {
    vec4 particles2d_update;
};

layout(binding=0) buffer particles2d_particles {
    uvec4 particles2d_list[];
};

layout(binding=1) readonly buffer particles2d_state {
    uint particles2d_words[];
};

float particles2d_delta_seconds() {
    return particles2d_update.x;
}

vec2 particles2d_center() {
    return particles2d_update.yz;
}

uint particles2d_count() {
    return particles2d_words[0];
}

Particle2D particles2d_load(uint index) {
    return particles2d_unpack(particles2d_list[index * 4u], particles2d_list[index * 4u + 1u], particles2d_list[index * 4u + 2u], particles2d_list[index * 4u + 3u]);
}

void particles2d_store(uint index, Particle2D particle) {
    for (int part = 0; part < 4; ++part) {
        particles2d_list[index * 4u + uint(part)] = particles2d_part(particle, part);
    }
}
@end
