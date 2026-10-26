// The kernels of the particles of 2D that simulate on the GPU, which `particles2d::GpuEmitter2D` runs in the compute pass of the frame, step by step as the emitter updates, and which keep every particle in the order it was born, as the simulation on the CPU does. A step plans its dispatches, moves the particles, marks the ones that live and fires the sub-emitters of the hits, the lives and the deaths, scans the marks, compacts the particles that live into the other buffer of particles, gives birth to the particles of the emission after them and samples the trails, and the births of a sub-emitter follow the step of its parent. A draw writes the sprites, the lights and the trails of the particles. The words of `particles2d_inputs` hold the settings of the emitter from the places that `particles2d_settings` names, and the words of `particles2d_state` hold the counts of the emitter, the sums of the scan, the marks of the particles and the particles that the emitter asks its sub-emitters to spawn.
@include haylen/particles2d.glsl

@block particles2d_params
// A step of an emitter: the seconds, its center in the space of its particles and its clock, where it stands in the world with its scale and its rotation, the point of the world that the positions of its particles are relative to with the size of a pixel of a draw, which of the two regions of the trails holds the trails of the particles with the seed of the step, the slot of the ring of the trails and the length of the trails, the words of its parent where the records of its births wait with their room and the pass of a dispatch that runs twice, and for each request of the emission the segment it spawns along, the velocity it passes on, the seconds of the step its births spread over and the seconds after them, its tint, its count and the share of the emission cycle it starts at, then the area of the distance field that the particles collide with and its columns and rows.
layout(binding=0) uniform particles2d_params {
    vec4 step_update;
    vec4 step_place;
    vec4 step_origin;
    ivec4 step_words;
    ivec4 birth_words;
    vec4 spawn_from[2];
    vec4 spawn_motion[2];
    vec4 spawn_tint[2];
    ivec4 spawn_words;
    vec4 spawn_cycle;
    vec4 field_area;
    ivec4 field_words;
};

// The words of the step as unsigned words, since uniform blocks hold signed ones.
uvec4 step_counts() {
    return uvec4(step_words);
}

uvec4 step_births() {
    return uvec4(birth_words);
}

uvec4 spawn_counts() {
    return uvec4(spawn_words);
}

uvec4 field_cells() {
    return uvec4(field_words);
}
@end

@block particles2d_settings
// The places of the settings of an emitter in the words of its inputs, which `GpuEmitter2D` writes in the same order.
const int kFlags = 0;
const int kShape = 1;
const int kDirectionMode = 2;
const int kCollisionType = 3;
const int kCollisionResult = 4;
const int kFrameMode = 5;
const int kTintMode = 6;
const int kDirection = 8;
const int kSpread = 9;
const int kLifetime = 10;
const int kSpeed = 12;
const int kStartSize = 14;
const int kEndSize = 16;
const int kEndSizeScale = 18;
const int kAspect = 20;
const int kRotation = 22;
const int kSpin = 24;
const int kRadial = 26;
const int kTangential = 28;
const int kGravity = 30;
const int kDamping = 32;
const int kTurbulence = 33;
const int kCollisionY = 36;
const int kCollisionArea = 37;
const int kBounce = 41;
const int kFriction = 42;
const int kLifeLoss = 43;
const int kSizeScale = 44;
const int kBounds = 45;
const int kStretch = 49;
const int kRotationStep = 50;
const int kPixelSnap = 52;
const int kFrameRate = 53;
const int kShapeSize = 54;
const int kShapeAngle = 56;
const int kShapeArcAngles = 57;
const int kShapeThickness = 59;
const int kColors = 62;
const int kColorTimes = 64;
const int kFrames = 65;
const int kTints = 67;
const int kAttractors = 69;
const int kShapeWeights = 71;
const int kShapePoints = 73;
const int kImagePoints = 75;
const int kImageSize = 77;
const int kNoise = 79;
const int kSizeCurve = 80;
const int kSpeedCurve = 81;
const int kSpinCurve = 82;
const int kSubEmitters = 83;
const int kTrailLength = 85;
const int kTrailWidths = 87;
const int kTrailColors = 89;
const int kLights = 91;
const int kMaxParticles = 94;
const int kFlatten = 96;
const int kLightRecord = 100;

// The flags of the first word.
const uint kLocalSpace = 1u;
const uint kAlignToVelocity = 2u;
const uint kHasSpeedCurve = 4u;
const uint kHasSpinCurve = 8u;
const uint kLinearSize = 16u;
const uint kColorSteps = 32u;
const uint kHasBounds = 64u;
const uint kWrapBounds = 128u;
const uint kColorFromImage = 256u;
const uint kHasEndSizeScale = 512u;
const uint kNewestFirst = 1024u;

// The words of the state: the count of the live particles, the ones the last compaction kept, the ones the last spawn made and how many of them the first request made, every particle the emitter spawned and the count before the last spawn, the count before the step, where the two regions of the trails, the sums of the workgroups, the records of the sub-emitters and the counts of the records lie, with the most workgroups and the count of the sub-emitters, which the emitter writes once, and for each sub-emitter the records that the step fires and the records that the births fire after them.
const int kCount = 0;
const int kKept = 1;
const int kMade = 2;
const int kMadeFirst = 3;
const int kSpawned = 4;
const int kSpawnedBefore = 5;
const int kPrevious = 6;
const int kTrails = 7;
const int kBlocks = 8;
const int kGroups = 9;
const int kRecords = 10;
const int kSubCount = 11;
const int kTriggerCounts = 12;

// The words of the arguments.
const int kParticleGroups = 0;
const int kBirthGroups = 3;
const int kSpriteDraw = 6;
const int kLightDraw = 10;
const int kTrailDraw = 14;
const int kLightGroups = 19;
const int kLiveGroups = 22;

// The flags of a particle.
const uint kStuck = 1u;
const uint kHit = 2u;
const uint kTrailShift = 8u;

// The shapes, the modes and the results, in the order of their enums.
const uint kShapePoint = 0u;
const uint kShapeCircle = 1u;
const uint kShapeRing = 2u;
const uint kShapeRectangle = 3u;
const uint kShapeCone = 4u;
const uint kShapeEllipse = 5u;
const uint kShapeRectangleEdge = 6u;
const uint kShapeArc = 7u;
const uint kShapePolygon = 8u;
const uint kShapePolyline = 9u;
const uint kShapeImage = 10u;
const uint kCollisionFloor = 1u;
const uint kCollisionBounds = 2u;
const uint kCollisionWorld = 3u;
const uint kCollisionField = 4u;
const uint kResultBounce = 0u;
const uint kResultStick = 1u;
const uint kResultDie = 2u;
const uint kTriggerBirth = 0u;
const uint kTriggerDeath = 1u;
const uint kTriggerCollision = 2u;
const uint kTriggerAlive = 3u;

// Hits slower than this only stop a particle against the surface, as on the CPU.
const float kRestingSpeed = 30.0;
const float kTau = 6.2831853;
const float kPi = 3.1415927;
const int kCurveSamples = 64;
const int kSubEmitterWords = 12;
const int kTriggerWords = 8;
@end

@block particles2d_reading
float setting(int index) {
    return uintBitsToFloat(inputs_words[index]);
}

uint setting_word(int index) {
    return inputs_words[index];
}

vec2 setting_pair(int index) {
    return vec2(setting(index), setting(index + 1));
}

bool has_flag(uint flag) {
    return (setting_word(kFlags) & flag) != 0u;
}

// The random numbers of a step come from the seed of the step and the place of the invocation, so every invocation draws its own sequence.
uint hash_word(uint value) {
    uint state = value * 747796405u + 2891336453u;
    uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

uint next_word(inout uint seed) {
    seed = hash_word(seed);
    return seed;
}

float next_float(inout uint seed) {
    return float(next_word(seed) >> 8u) / 16777216.0;
}

float next_range(inout uint seed, float low, float high) {
    return low + (high - low) * next_float(seed);
}

float pick(inout uint seed, int index) {
    float low = setting(index);
    float high = setting(index + 1);
    return low == high ? low : next_range(seed, low, high);
}

uint pick_count(inout uint seed, uint low, uint high) {
    return low == high ? low : low + next_word(seed) % (high - low + 1u);
}

vec2 rotate(vec2 point, float angle) {
    float c = cos(angle);
    float s = sin(angle);
    return vec2(point.x * c - point.y * s, point.x * s + point.y * c);
}

vec2 from_angle(float angle, float length_value) {
    return vec2(cos(angle), sin(angle)) * length_value;
}

// The curves of the emitter come as 64 samples from the start to the end of the life, between which the curve runs straight.
float curve_at(int index, float life) {
    int first = int(setting_word(index));
    float place = clamp(life, 0.0, 1.0) * float(kCurveSamples - 1);
    int low = min(int(place), kCurveSamples - 2);
    float low_value = setting(first + low);
    return low_value + (setting(first + low + 1) - low_value) * (place - float(low));
}

float ease_down(int curve, uint flag, float life) {
    return has_flag(flag) ? 1.0 - curve_at(curve, life) : 1.0;
}

vec4 unpack_color(uint packed) {
    return unpackUnorm4x8(packed);
}

vec4 color_of(int first) {
    return vec4(setting(first), setting(first + 1), setting(first + 2), setting(first + 3));
}

// The color over the life, as `Emitter::colorAt` blends it.
vec4 color_at(float life) {
    int count = int(setting_word(kColors));
    int first = int(setting_word(kColors + 1));
    if (count == 1) {
        return color_of(first);
    }

    float progress = clamp(life, 0.0, 1.0);
    bool steps = has_flag(kColorSteps);
    int times = int(setting_word(kColorTimes));
    if (times == 0) {
        if (steps) {
            return color_of(first + 4 * min(int(progress * float(count)), count - 1));
        }

        float scaled = progress * float(count - 1);
        int index = min(int(scaled), count - 2);
        return mix(color_of(first + 4 * index), color_of(first + 4 * index + 4), scaled - float(index));
    }

    int after = 0;
    while (after < count && setting(times + after) <= progress) {
        after += 1;
    }

    if (after == 0) {
        return color_of(first);
    }

    int index = after - 1;
    if (index + 1 >= count || steps) {
        return color_of(first + 4 * index);
    }

    float span = setting(times + index + 1) - setting(times + index);
    return span > 0.0 ? mix(color_of(first + 4 * index), color_of(first + 4 * index + 4), (progress - setting(times + index)) / span) : color_of(first + 4 * index + 4);
}

float life_of(Particle2D particle) {
    return min(particle.age / particle.lifetime, 1.0);
}

vec4 particle_color(Particle2D particle) {
    return color_at(particle.age / particle.lifetime) * unpack_color(particle.tint);
}

float size_at(Particle2D particle, float life) {
    float eased = has_flag(kLinearSize) ? life : curve_at(kSizeCurve, life);
    return particle.start_size + (particle.end_size - particle.start_size) * eased;
}

float contact_radius(Particle2D particle, float life) {
    return size_at(particle, life) * 0.5 * setting(kSizeScale);
}

// Lays a point of the simulation on the tilted plane of the emitter, which passes through the emitter and shortens every height above or below it.
vec2 place_on_plane(vec2 at) {
    return vec2(at.x, step_place.y + (at.y - step_place.y) * setting(kFlatten));
}

vec2 eased_velocity(Particle2D particle) {
    return particle.velocity * ease_down(kSpeedCurve, kHasSpeedCurve, min(particle.age / particle.lifetime, 1.0));
}
@end

@block particles2d_noise
// The simplex noise of `math::Noise2D` over the permutation of its seed, which the inputs keep four bytes to a word.
const vec2 kGradients[8] = vec2[8](vec2(1.0, 0.0), vec2(-1.0, 0.0), vec2(0.0, 1.0), vec2(0.0, -1.0), vec2(0.70710678, 0.70710678), vec2(-0.70710678, 0.70710678), vec2(0.70710678, -0.70710678), vec2(-0.70710678, -0.70710678));

uint noise_byte(int index) {
    uint word = setting_word(int(setting_word(kNoise)) + index / 4);
    return (word >> (uint(index % 4) * 8u)) & 255u;
}

int noise_cell(float floored) {
    float wrapped = floored - 256.0 * trunc(floored / 256.0);
    return int(wrapped);
}

uint noise_hash(int x, int y) {
    return noise_byte(int(noise_byte(x & 255)) + (y & 255));
}

float noise_corner(uint corner_hash, float x, float y) {
    float falloff = 0.5 - x * x - y * y;
    if (falloff <= 0.0) {
        return 0.0;
    }

    vec2 direction = kGradients[corner_hash & 7u];
    float squared = falloff * falloff;
    return squared * squared * dot(direction, vec2(x, y));
}

float simplex(float x, float y) {
    const float kSkew = 0.36602540378;
    const float kUnskew = 0.21132486540;
    float skew = (x + y) * kSkew;
    float floor_i = floor(x + skew);
    float floor_j = floor(y + skew);
    int i = noise_cell(floor_i);
    int j = noise_cell(floor_j);
    float unskew = (floor_i + floor_j) * kUnskew;
    float x0 = x - (floor_i - unskew);
    float y0 = y - (floor_j - unskew);
    int i1 = x0 > y0 ? 1 : 0;
    int j1 = x0 > y0 ? 0 : 1;
    float x1 = x0 - float(i1) + kUnskew;
    float y1 = y0 - float(j1) + kUnskew;
    float x2 = x0 - 1.0 + 2.0 * kUnskew;
    float y2 = y0 - 1.0 + 2.0 * kUnskew;
    float total = noise_corner(noise_hash(i, j), x0, y0) + noise_corner(noise_hash(i + i1, j + j1), x1, y1) + noise_corner(noise_hash(i + 1, j + 1), x2, y2);
    return clamp(total * 70.0, -1.0, 1.0);
}
@end

@block particles2d_field
// The distance of the field at a point, blended between the four cells around it, which outside the area adds the distance to the area, as `DistanceField2D::getDistance` reads it.
float field_distance(vec2 point) {
    vec2 low = field_area.xy;
    vec2 high = field_area.xy + field_area.zw;
    vec2 kept = clamp(point, low, high);
    float outside = length(point - kept);
    int columns = int(field_cells().x);
    int rows = int(field_cells().y);
    vec2 cell = field_area.zw / vec2(float(columns), float(rows));
    float u = clamp((kept.x - low.x) / cell.x - 0.5, 0.0, float(columns - 1));
    float v = clamp((kept.y - low.y) / cell.y - 0.5, 0.0, float(rows - 1));
    int left = min(int(u), columns - 2);
    int top = min(int(v), rows - 2);
    float across = u - float(left);
    float down = v - float(top);
    float a = texelFetch(sampler2D(particles2d_field, particles2d_field_sampler), ivec2(left, top), 0).r;
    float b = texelFetch(sampler2D(particles2d_field, particles2d_field_sampler), ivec2(left + 1, top), 0).r;
    float c = texelFetch(sampler2D(particles2d_field, particles2d_field_sampler), ivec2(left, top + 1), 0).r;
    float d = texelFetch(sampler2D(particles2d_field, particles2d_field_sampler), ivec2(left + 1, top + 1), 0).r;
    float upper = a + (b - a) * across;
    float lower = c + (d - c) * across;
    return upper + (lower - upper) * down + outside;
}

vec2 field_normal(vec2 point) {
    vec2 cell = field_area.zw / vec2(float(field_cells().x), float(field_cells().y));
    vec2 slope = vec2(field_distance(point + vec2(cell.x, 0.0)) - field_distance(point - vec2(cell.x, 0.0)), field_distance(point + vec2(0.0, cell.y)) - field_distance(point - vec2(0.0, cell.y)));
    float slope_length = length(slope);
    return slope_length > 1e-6 ? slope / slope_length : vec2(0.0);
}
@end

@block particles2d_motion
// Places a particle against the surface it hit and bounces, sticks or kills it, as `Emitter::collide` does. Slow hits only stop it against the surface.
void collide(inout Particle2D particle, vec2 contact, vec2 normal) {
    particle.position = contact;
    float into = dot(particle.velocity, normal);
    if (into >= -kRestingSpeed * step_place.z) {
        particle.velocity -= normal * min(into, 0.0);
        return;
    }

    particle.flags |= kHit;
    particle.age += setting(kLifeLoss) * particle.lifetime;
    uint result = setting_word(kCollisionResult);
    if (result == kResultBounce) {
        vec2 along = particle.velocity - normal * into;
        particle.velocity = along * (1.0 - setting(kFriction)) - normal * (into * setting(kBounce));
    } else if (result == kResultStick) {
        particle.velocity = vec2(0.0);
        particle.flags |= kStuck;
    } else {
        particle.age = particle.lifetime;
    }
}

// Moves a particle for the seconds, as `Emitter::simulate` does, with the collision of the floor, the bounds and the field and the bounds of the emitter.
void simulate(inout Particle2D particle, float seconds) {
    float scale = step_place.z;
    vec2 position = step_place.xy;
    vec2 center = step_update.yz;
    float rotation = step_place.w;
    bool local_space = has_flag(kLocalSpace);
    particle.age += seconds;
    particle.flags &= ~kHit;
    if ((particle.flags & kStuck) != 0u) {
        return;
    }

    vec2 acceleration = setting_pair(kGravity) * scale;
    vec2 away = particle.position - center;
    if ((particle.radial != 0.0 || particle.tangential != 0.0) && (away.x != 0.0 || away.y != 0.0)) {
        vec2 outward = normalize(away);
        acceleration += outward * particle.radial + vec2(-outward.y, outward.x) * particle.tangential;
    }

    float strength = setting(kTurbulence);
    if (strength != 0.0) {
        float flow = step_update.w * setting(kTurbulence + 2);
        vec2 sampled = (local_space ? particle.position + position : particle.position) * setting(kTurbulence + 1);
        acceleration += vec2(simplex(sampled.x + flow, sampled.y), simplex(sampled.x - 37.1, sampled.y + 11.3 + flow)) * (strength * scale);
    }

    int attractors = int(setting_word(kAttractors));
    int attractor_first = int(setting_word(kAttractors + 1));
    for (int index = 0; index < attractors; ++index) {
        int at = attractor_first + index * 6;
        vec2 placed = setting_pair(at);
        vec2 world = setting_word(at + 5) != 0u ? placed : position + rotate(placed, rotation) * scale;
        vec2 toward = world - (local_space ? position : vec2(0.0)) - particle.position;
        float distance_value = length(toward);
        if (distance_value <= setting(at + 4) * scale) {
            particle.age = particle.lifetime;
            break;
        }

        float reach = setting(at + 3) * scale;
        if (distance_value < reach) {
            acceleration += toward / distance_value * (setting(at + 2) * scale * (1.0 - distance_value / reach));
        }
    }

    float life = min(particle.age / particle.lifetime, 1.0);
    float damping = exp(-setting(kDamping) * seconds);
    particle.velocity = (particle.velocity + acceleration * seconds) * damping;
    particle.position += particle.velocity * (ease_down(kSpeedCurve, kHasSpeedCurve, life) * seconds);
    particle.rotation += particle.spin * (ease_down(kSpinCurve, kHasSpinCurve, life) * seconds);

    uint collision = setting_word(kCollisionType);
    if (collision == kCollisionFloor) {
        float floor_y = center.y + setting(kCollisionY) * scale - contact_radius(particle, life);
        if (particle.position.y > floor_y) {
            collide(particle, vec2(particle.position.x, floor_y), vec2(0.0, -1.0));
        }
    } else if (collision == kCollisionBounds) {
        float reach = contact_radius(particle, life);
        vec2 low = center + setting_pair(kCollisionArea) * scale + vec2(reach);
        vec2 high = low + setting_pair(kCollisionArea + 2) * scale - vec2(reach * 2.0);
        if (particle.position.x < low.x) {
            collide(particle, vec2(low.x, particle.position.y), vec2(1.0, 0.0));
        } else if (particle.position.x > high.x) {
            collide(particle, vec2(high.x, particle.position.y), vec2(-1.0, 0.0));
        }

        if (particle.position.y < low.y) {
            collide(particle, vec2(particle.position.x, low.y), vec2(0.0, 1.0));
        } else if (particle.position.y > high.y) {
            collide(particle, vec2(particle.position.x, high.y), vec2(0.0, -1.0));
        }
    } else if (collision == kCollisionField && field_cells().x > 0u) {
        // A particle nearer to a shape than its contact radius moves out along the field until it touches the shape.
        vec2 world = step_origin.xy + particle.position;
        float gap = field_distance(world) - contact_radius(particle, life);
        vec2 normal = gap < 0.0 ? field_normal(world) : vec2(0.0);
        if (normal.x != 0.0 || normal.y != 0.0) {
            collide(particle, particle.position - normal * gap, normal);
        }
    }

    if (has_flag(kHasBounds)) {
        vec2 low = center + setting_pair(kBounds) * scale;
        vec2 size = setting_pair(kBounds + 2) * scale;
        vec2 high = low + size;
        bool inside = particle.position.x >= low.x && particle.position.y >= low.y && particle.position.x < high.x && particle.position.y < high.y;
        if (!inside) {
            if (!has_flag(kWrapBounds)) {
                particle.age = particle.lifetime;
            } else {
                vec2 shifted = particle.position - low;
                particle.position = low + mod(mod(shifted, size) + size, size);
            }
        }
    }
}
@end

@block particles2d_world
// The shapes of the physics world around the emitter, which the emitter gathers into a grid over its collision area: the columns and the rows of the grid, the corner and the size of a cell, the count of the parts, and where the first part of each cell, the parts of the cells and the parts themselves start. Each part takes 20 words: its kind in the order of `Simulation2D::Part::Kind`, its count of points, its radius, a word of padding and eight points.
const int kWorldColumns = 0;
const int kWorldRows = 1;
const int kWorldCorner = 2;
const int kWorldCell = 4;
const int kWorldCellStarts = 7;
const int kWorldCellParts = 8;
const int kWorldParts = 9;
const int kPartWords = 20;
const uint kPartCircle = 0u;
const uint kPartCapsule = 1u;
const uint kPartSegment = 2u;
const uint kPartPolygon = 3u;
const uint kPartChainSegment = 4u;

// The hit of a ray that moves by its translation from its origin: the fraction of the translation, the point and the normal, at a fraction above 1 without a hit.
struct RayHit {
    float fraction;
    vec2 point;
    vec2 normal;
};

float world_float(int index) {
    return uintBitsToFloat(collision_words[index]);
}

vec2 part_point(int part, int index) {
    int first = part + 4 + index * 2;
    return vec2(world_float(first), world_float(first + 1));
}

void keep_nearer(inout RayHit best, float fraction, vec2 origin, vec2 translation, vec2 normal) {
    if (fraction >= 0.0 && fraction <= 1.0 && fraction < best.fraction) {
        best.fraction = fraction;
        best.point = origin + translation * fraction;
        best.normal = normal;
    }
}

// A ray that starts inside a circle does not hit it.
void cast_circle(inout RayHit best, vec2 origin, vec2 translation, vec2 center, float radius) {
    vec2 s = origin - center;
    float length_squared = dot(translation, translation);
    float c = dot(s, s) - radius * radius;
    if (length_squared == 0.0 || c < 0.0) {
        return;
    }

    float b = dot(s, translation);
    float sigma = b * b - length_squared * c;
    if (sigma < 0.0) {
        return;
    }

    float fraction = (-b - sqrt(sigma)) / length_squared;
    vec2 point = origin + translation * fraction;
    keep_nearer(best, fraction, origin, translation, normalize(point - center));
}

// The segment of a shape as Box2D casts it: a segment of a chain is hit only from its right, looking from its first point to its second.
void cast_segment(inout RayHit best, vec2 origin, vec2 translation, vec2 first, vec2 second, bool one_sided) {
    vec2 edge = second - first;
    if (one_sided && (origin.x - first.x) * edge.y - (origin.y - first.y) * edge.x < 0.0) {
        return;
    }

    float edge_length = length(edge);
    if (edge_length == 0.0) {
        return;
    }

    vec2 unit = edge / edge_length;
    vec2 normal = vec2(unit.y, -unit.x);
    float numerator = dot(normal, first - origin);
    float denominator = dot(normal, translation);
    if (denominator == 0.0) {
        return;
    }

    float fraction = numerator / denominator;
    if (fraction < 0.0 || fraction > 1.0) {
        return;
    }

    float along = dot(origin + translation * fraction - first, unit);
    if (along < 0.0 || along > edge_length) {
        return;
    }

    keep_nearer(best, fraction, origin, translation, numerator > 0.0 ? -normal : normal);
}

float distance_to_segment(vec2 point, vec2 first, vec2 second) {
    vec2 edge = second - first;
    float length_squared = dot(edge, edge);
    float along = length_squared > 0.0 ? clamp(dot(point - first, edge) / length_squared, 0.0, 1.0) : 0.0;
    return length(point - (first + edge * along));
}

// A capsule is the two circles of its ends and the two sides between them.
void cast_capsule(inout RayHit best, vec2 origin, vec2 translation, vec2 first, vec2 second, float radius) {
    if (distance_to_segment(origin, first, second) < radius) {
        return;
    }

    cast_circle(best, origin, translation, first, radius);
    cast_circle(best, origin, translation, second, radius);
    vec2 edge = second - first;
    float edge_length = length(edge);
    if (edge_length == 0.0) {
        return;
    }

    vec2 side = vec2(edge.y, -edge.x) / edge_length * radius;
    cast_segment(best, origin, translation, first + side, second + side, true);
    cast_segment(best, origin, translation, second - side, first - side, true);
}

// A convex polygon, whose points run counterclockwise, clips the ray against the planes of its sides, and a rounded one adds the capsules of its sides.
void cast_polygon(inout RayHit best, vec2 origin, vec2 translation, int part, int count, float radius) {
    float lower = 0.0;
    float upper = 1.0;
    int entered = -1;
    bool inside = true;
    bool missed = false;
    for (int index = 0; index < count; ++index) {
        vec2 first = part_point(part, index);
        vec2 second = part_point(part, (index + 1) % count);
        vec2 edge = second - first;
        vec2 normal = normalize(vec2(edge.y, -edge.x));
        float numerator = dot(normal, first - origin);
        float denominator = dot(normal, translation);
        inside = inside && numerator >= 0.0;
        if (radius > 0.0 && distance_to_segment(origin, first, second) < radius) {
            return;
        }

        if (denominator == 0.0) {
            missed = missed || numerator < 0.0;
        } else if (denominator < 0.0 && numerator < lower * denominator) {
            lower = numerator / denominator;
            entered = index;
        } else if (denominator > 0.0 && numerator < upper * denominator) {
            upper = numerator / denominator;
        }
    }

    if (inside) {
        return;
    }

    if (!missed && upper >= lower && entered >= 0) {
        vec2 first = part_point(part, entered);
        vec2 edge = part_point(part, (entered + 1) % count) - first;
        keep_nearer(best, lower, origin, translation, normalize(vec2(edge.y, -edge.x)));
    }

    if (radius > 0.0) {
        for (int index = 0; index < count; ++index) {
            cast_capsule(best, origin, translation, part_point(part, index), part_point(part, (index + 1) % count), radius);
        }
    }
}

void cast_part(inout RayHit best, vec2 origin, vec2 translation, int part) {
    uint kind = collision_words[part];
    int count = int(collision_words[part + 1]);
    float radius = world_float(part + 2);
    if (kind == kPartCircle) {
        cast_circle(best, origin, translation, part_point(part, 0), radius);
    } else if (kind == kPartCapsule) {
        cast_capsule(best, origin, translation, part_point(part, 0), part_point(part, 1), radius);
    } else if (kind == kPartSegment || kind == kPartChainSegment) {
        cast_segment(best, origin, translation, part_point(part, 0), part_point(part, 1), kind == kPartChainSegment);
    } else {
        cast_polygon(best, origin, translation, part, count, radius);
    }
}

// Walks the cells of the grid that the ray crosses, in order, and stops after the cell of the nearest hit.
RayHit cast_world(vec2 origin, vec2 translation) {
    RayHit best = RayHit(2.0, vec2(0.0), vec2(0.0));
    int columns = int(collision_words[kWorldColumns]);
    int rows = int(collision_words[kWorldRows]);
    if (columns == 0) {
        return best;
    }

    vec2 corner = vec2(world_float(kWorldCorner), world_float(kWorldCorner + 1));
    vec2 cell = vec2(world_float(kWorldCell), world_float(kWorldCell + 1));
    vec2 size = cell * vec2(float(columns), float(rows));
    vec2 start = (origin - corner) / cell;
    vec2 travel = translation / cell;

    // The ray enters the grid where it first crosses its area.
    float enter = 0.0;
    float leave = 1.0;
    for (int axis = 0; axis < 2; ++axis) {
        float extent = axis == 0 ? float(columns) : float(rows);
        if (travel[axis] == 0.0) {
            if (start[axis] < 0.0 || start[axis] > extent) {
                return best;
            }
        } else {
            float near_side = (0.0 - start[axis]) / travel[axis];
            float far_side = (extent - start[axis]) / travel[axis];
            enter = max(enter, min(near_side, far_side));
            leave = min(leave, max(near_side, far_side));
        }
    }

    if (enter > leave || size.x <= 0.0) {
        return best;
    }

    vec2 entry = start + travel * enter;
    ivec2 at = clamp(ivec2(floor(entry)), ivec2(0), ivec2(columns - 1, rows - 1));
    ivec2 direction = ivec2(sign(travel));
    vec2 next_edge = vec2(at) + max(vec2(direction), vec2(0.0));
    vec2 crossing = vec2(travel.x != 0.0 ? (next_edge.x - start.x) / travel.x : 2.0, travel.y != 0.0 ? (next_edge.y - start.y) / travel.y : 2.0);
    vec2 per_cell = vec2(travel.x != 0.0 ? abs(1.0 / travel.x) : 2.0, travel.y != 0.0 ? abs(1.0 / travel.y) : 2.0);
    int starts = int(collision_words[kWorldCellStarts]);
    int listed = int(collision_words[kWorldCellParts]);
    int parts = int(collision_words[kWorldParts]);
    for (int steps = 0; steps < columns + rows; ++steps) {
        int cell_index = at.y * columns + at.x;
        int first = int(collision_words[starts + cell_index]);
        int last = int(collision_words[starts + cell_index + 1]);
        for (int entry_index = first; entry_index < last; ++entry_index) {
            cast_part(best, origin, translation, parts + int(collision_words[listed + entry_index]) * kPartWords);
        }

        float cell_end = min(crossing.x, crossing.y);
        if (best.fraction <= cell_end || cell_end > leave) {
            break;
        }

        if (crossing.x < crossing.y) {
            at.x += direction.x;
            crossing.x += per_cell.x;
        } else {
            at.y += direction.y;
            crossing.y += per_cell.y;
        }

        if (at.x < 0 || at.y < 0 || at.x >= columns || at.y >= rows) {
            break;
        }
    }

    return best;
}

// Casts the move of a particle from where it was through the shapes of the world, as `Emitter::collideWithWorld` does: the ray reaches the contact radius past the move, and a particle that hits stops that far from the surface.
void collide_with_world(inout Particle2D particle, vec2 before) {
    vec2 move = particle.position - before;
    bool moving = (particle.flags & kStuck) == 0u && (move.x != 0.0 || move.y != 0.0);
    if (!moving) {
        return;
    }

    float life = min(particle.age / particle.lifetime, 1.0);
    float reach = contact_radius(particle, life);
    vec2 from = step_origin.xy + before;
    RayHit hit = cast_world(from, move + normalize(move) * reach);
    if (hit.fraction <= 1.0) {
        collide(particle, hit.point - step_origin.xy + hit.normal * (reach + 0.01), hit.normal);
    }
}
@end

@block particles2d_birth
vec2 shape_point(int index) {
    return setting_pair(int(setting_word(kShapePoints + 1)) + index * 2);
}

// Picks a point of the spawn area before the emitter turns and scales it, as `Emitter::pickShapePoint` does, with the pixel of an image shape.
vec2 pick_shape_point(inout uint seed, out int pixel) {
    uint shape = setting_word(kShape);
    vec2 size = setting_pair(kShapeSize);
    float thickness = setting(kShapeThickness) > 0.0 ? next_range(seed, -0.5, 0.5) * setting(kShapeThickness) : 0.0;
    pixel = 0;
    if (shape == kShapeCircle) {
        return from_angle(next_range(seed, 0.0, kTau), size.x * sqrt(next_float(seed)));
    }

    if (shape == kShapeRing) {
        return from_angle(next_range(seed, 0.0, kTau), size.x + thickness);
    }

    if (shape == kShapeRectangle) {
        return vec2(next_range(seed, -size.x, size.x), next_range(seed, -size.y, size.y));
    }

    if (shape == kShapeEllipse) {
        vec2 unit = from_angle(next_range(seed, 0.0, kTau), sqrt(next_float(seed)));
        return unit * size;
    }

    if (shape == kShapeRectangleEdge) {
        // A walk along the outline from the top-left corner picks each side by its length.
        float along = next_range(seed, 0.0, 4.0 * (size.x + size.y));
        vec2 corners[4] = vec2[4](vec2(-size.x, -size.y), vec2(size.x, -size.y), vec2(size.x, size.y), vec2(-size.x, size.y));
        vec2 directions[4] = vec2[4](vec2(1.0, 0.0), vec2(0.0, 1.0), vec2(-1.0, 0.0), vec2(0.0, -1.0));
        for (int side = 0; side < 4; ++side) {
            float side_length = side % 2 == 0 ? size.x * 2.0 : size.y * 2.0;
            if (along <= side_length || side == 3) {
                vec2 direction = directions[side];
                return corners[side] + direction * along + vec2(-direction.y, direction.x) * thickness;
            }

            along -= side_length;
        }

        return vec2(0.0);
    }

    if (shape == kShapeArc) {
        return from_angle(next_range(seed, setting(kShapeArcAngles), setting(kShapeArcAngles + 1)), size.x + thickness);
    }

    if (shape == kShapePolygon) {
        int weights = int(setting_word(kShapeWeights + 1));
        int count = int(setting_word(kShapeWeights));
        float target = next_range(seed, 0.0, setting(weights + count - 4));
        int triangle = 0;
        while (triangle + 4 < count && setting(weights + triangle) < target) {
            triangle += 4;
        }

        vec2 a = shape_point(int(setting(weights + triangle + 1)));
        vec2 b = shape_point(int(setting(weights + triangle + 2)));
        vec2 c = shape_point(int(setting(weights + triangle + 3)));
        float u = next_float(seed);
        float v = next_float(seed);
        if (u + v > 1.0) {
            u = 1.0 - u;
            v = 1.0 - v;
        }

        return a + (b - a) * u + (c - a) * v;
    }

    if (shape == kShapePolyline) {
        int weights = int(setting_word(kShapeWeights + 1));
        int count = int(setting_word(kShapeWeights));
        float target = next_range(seed, 0.0, setting(weights + count - 1));
        int segment = 0;
        while (segment < count - 1 && setting(weights + segment) < target) {
            segment += 1;
        }

        vec2 from = shape_point(segment);
        vec2 to = shape_point(segment + 1);
        vec2 along = mix(from, to, next_float(seed));
        if (from == to) {
            return along;
        }

        vec2 direction = normalize(to - from);
        return along + vec2(-direction.y, direction.x) * thickness;
    }

    if (shape == kShapeImage) {
        int count = int(setting_word(kImagePoints));
        int first = int(setting_word(kImagePoints + 1));
        pixel = int(next_word(seed) % uint(count));
        vec2 image_size = setting_pair(kImageSize);
        vec2 scale_of_pixel = size.x == 0.0 && size.y == 0.0 ? vec2(1.0) : size / image_size;
        vec2 jitter = vec2(next_range(seed, -0.5, 0.5), next_range(seed, -0.5, 0.5));
        return (setting_pair(first + pixel * 2) + jitter) * scale_of_pixel;
    }

    return vec2(0.0);
}

// The tint that a new particle takes, as `Emitter::pickTint` picks it, where the spawned count numbers the particle among every particle the emitter spawned.
vec4 pick_tint(inout uint seed, int pixel, uint spawned, float cycle) {
    if (has_flag(kColorFromImage)) {
        int count = int(setting_word(kImagePoints));
        int first = int(setting_word(kImagePoints + 1));
        return unpack_color(setting_word(first + count * 2 + pixel));
    }

    int count = int(setting_word(kTints));
    if (count == 0) {
        return vec4(1.0);
    }

    int first = int(setting_word(kTints + 1));
    uint mode = setting_word(kTintMode);
    if (mode == 0u) {
        return unpack_color(setting_word(first + int(next_word(seed) % uint(count))));
    }

    if (mode == 1u) {
        return unpack_color(setting_word(first + int(spawned % uint(count))));
    }

    return unpack_color(setting_word(first + min(int(cycle * float(count)), count - 1)));
}

// Makes a particle where the emitter spawns it, as `Emitter::spawnParticle` does.
Particle2D spawn_particle(inout uint seed, vec2 origin, vec2 inherited, vec4 tint, uint spawned, float cycle) {
    float scale = step_place.z;
    float rotation = step_place.w;
    int pixel;
    vec2 point = pick_shape_point(seed, pixel);
    vec2 offset = rotate(point, setting(kShapeAngle) + rotation) * scale;
    float jitter = next_range(seed, -setting(kSpread), setting(kSpread)) * 0.5;
    float outward = offset.x == 0.0 && offset.y == 0.0 ? next_range(seed, 0.0, kTau) : atan(offset.y, offset.x);
    uint mode = setting_word(kDirectionMode);
    float angle = mode == 0u ? setting(kDirection) + rotation + jitter : (mode == 1u ? outward + jitter : (mode == 2u ? outward + kPi + jitter : outward + kPi * 0.5 + jitter));
    if (setting_word(kShape) == kShapeCone) {
        offset = from_angle(angle, setting(kShapeSize) * scale * sqrt(next_float(seed)));
    }

    Particle2D particle;
    float speed = pick(seed, kSpeed) * scale;
    float start_size = pick(seed, kStartSize) * scale;
    particle.position = has_flag(kLocalSpace) ? offset : origin + offset;
    particle.velocity = from_angle(angle, speed) + inherited;
    particle.age = 0.0;
    particle.lifetime = pick(seed, kLifetime);
    particle.start_size = start_size;
    particle.end_size = has_flag(kHasEndSizeScale) ? start_size * pick(seed, kEndSizeScale) : pick(seed, kEndSize) * scale;
    particle.rotation = pick(seed, kRotation) + rotation;
    particle.spin = pick(seed, kSpin);
    particle.radial = pick(seed, kRadial) * scale;
    particle.tangential = pick(seed, kTangential) * scale;
    particle.tint = packUnorm4x8(pick_tint(seed, pixel, spawned, cycle) * tint);
    particle.aspect = pick(seed, kAspect);
    int frames = int(setting_word(kFrames));
    particle.frame = frames > 0 ? next_word(seed) % uint(frames) : 0u;
    particle.flags = 0u;
    return particle;
}

@end

@block particles2d_triggers
// The records of the sub-emitters lie in the state of their parent in the order of the particles that fire them, as the simulation on the CPU spawns them. A dispatch counts the records that each particle fires and a scan turns the counts of its workgroups into where they start, then a second dispatch fires them again from the same seeds and writes each record in its place, so the order never depends on which workgroup ran first.
const uint kPhaseStep = 0u;
const uint kPhaseBirth = 1u;

// Writes the records that one firing of the sub-emitter asks for from the place on, where the particle was the seconds ago, with the velocity and the color it passes on, as `Emitter::trigger` does, and the records past the room of the sub-emitter stay out.
void write_records(int sub, uint first, uint count, Particle2D particle, float lived) {
    int at = int(setting_word(kSubEmitters + 1)) + sub * kSubEmitterWords;
    uint capacity = setting_word(at + 7);
    vec2 velocity_now = eased_velocity(particle);
    vec2 where = place_on_plane(step_origin.xy + particle.position - velocity_now * lived);
    vec2 inherited = velocity_now * setting(at + 5);
    uint tint = setting_word(at + 6) != 0u ? packUnorm4x8(particle_color(particle)) : 0xFFFFFFFFu;
    int region = int(state_words[kRecords]) + int(setting_word(at + 8)) * kTriggerWords;
    for (uint slot = first; slot < min(first + count, capacity); ++slot) {
        int record = region + int(slot) * kTriggerWords;
        state_words[record] = floatBitsToUint(where.x);
        state_words[record + 1] = floatBitsToUint(where.y);
        state_words[record + 2] = floatBitsToUint(inherited.x);
        state_words[record + 3] = floatBitsToUint(inherited.y);
        state_words[record + 4] = tint;
        state_words[record + 5] = floatBitsToUint(lived);
    }
}

// Fires the sub-emitter for the particle at the index in the phase and gives in `total` how many records the firings ask for, writing them from the place on when `write` holds: a hit, every firing of the life of a particle that the step spreads along the way it went, and a death in the step, or a birth. The seed of each particle and sub-emitter is the same in both dispatches of a phase.
void fire(int sub, Particle2D particle, uint index, uint phase, uint first, bool write, out uint total) {
    int at = int(setting_word(kSubEmitters + 1)) + sub * kSubEmitterWords;
    uint kind = setting_word(at);
    uint capacity = setting_word(at + 7);
    uint seed = hash_word(step_counts().y ^ hash_word(index * 2u + phase) ^ hash_word(uint(sub) + 0x9E3779B9u));
    uint times = 0u;
    float lived = 0.0;
    float spread = 0.0;
    if (phase == kPhaseBirth) {
        times = kind == kTriggerBirth ? 1u : 0u;
        lived = particle.age;
    } else if (kind == kTriggerCollision) {
        times = (particle.flags & kHit) != 0u ? 1u : 0u;
    } else if (kind == kTriggerDeath) {
        times = particle.age >= particle.lifetime ? 1u : 0u;
    } else if (kind == kTriggerAlive) {
        // The firings of a step spread over it along the way the particle went, so a fast particle leaves a stream instead of a clump every frame.
        float due = setting(at + 3) * step_update.x + next_float(seed);
        times = due < float(capacity) ? uint(due) : capacity;
        spread = step_update.x;
    }

    total = 0u;
    for (uint repeat = 0u; repeat < times && total < capacity; ++repeat) {
        float probability = setting(at + 4);
        if (probability < 1.0 && !(next_float(seed) < probability)) {
            continue;
        }

        uint count = pick_count(seed, setting_word(at + 1), setting_word(at + 2));
        float when = spread > 0.0 ? spread * float(times - 1u - repeat) / float(times) : lived;
        if (write) {
            write_records(sub, first + total, count, particle, when);
        }

        total = min(total + count, capacity);
    }
}

// Returns how many records the firings of the sub-emitter for the particle at the index ask for in the phase, or none for an index past the particles.
uint fire_count(bool valid, int sub, Particle2D particle, uint index, uint phase) {
    uint total = 0u;
    if (valid) {
        fire(sub, particle, index, phase, 0u, false, total);
    }

    return total;
}
@end

@block particles2d_scan
// The workgroups of 128 invocations that scan their values, where each invocation of the workgroup reaches every call.
shared uint scan_values[128];

// Leaves in `scan_values` the sum of the values of each invocation and of the invocations before it in the workgroup.
void scan_inclusive(uint value) {
    uint local = gl_LocalInvocationID.x;
    scan_values[local] = value;
    barrier();
    for (uint step = 1u; step < 128u; step <<= 1u) {
        uint before = local >= step ? scan_values[local - step] : 0u;
        barrier();
        scan_values[local] += before;
        barrier();
    }
}

// Returns the sum of the values of the invocations before this one in the workgroup, and the sum of every value in `total`.
uint scan_workgroup(uint value, out uint total) {
    scan_inclusive(value);
    total = scan_values[127];
    uint inclusive = scan_values[gl_LocalInvocationID.x];
    barrier();
    return inclusive - value;
}

uint sum_workgroup(uint value) {
    scan_inclusive(value);
    uint total = scan_values[127];
    barrier();
    return total;
}

uint group_count(uint count) {
    return (count + 127u) / 128u;
}

// The place of the sum of a workgroup of an array of sums, where the first array counts the particles that live and each other one the records of a sub-emitter.
int block_of(int array, uint group) {
    return int(state_words[kBlocks]) + array * int(state_words[kGroups]) + int(group);
}
@end

@block particles2d_load
Particle2D load_particle(uint index) {
    return particles2d_unpack(particles_list[index * 4u], particles_list[index * 4u + 1u], particles_list[index * 4u + 2u], particles_list[index * 4u + 3u]);
}
@end

@block particles2d_store
void store_particle(uint index, Particle2D particle) {
    for (int part = 0; part < 4; ++part) {
        particles_list[index * 4u + uint(part)] = particles2d_part(particle, part);
    }
}
@end

@block particles2d_state_buffer
layout(binding=1) buffer particles2d_state {
    uint state_words[];
};
@end

@block particles2d_trails
// The point of the trail of a particle in a region of the trails, where the trail of each particle holds a ring of points that every sample writes at its slot.
int trail_word(uint region, uint particle, uint point) {
    uint length_value = step_counts().w;
    return int(state_words[kTrails] + ((region * setting_word(kMaxParticles) + particle) * length_value + point) * 2u);
}

vec2 trail_point(uint region, uint particle, uint point) {
    int word = trail_word(region, particle, point);
    return vec2(uintBitsToFloat(state_words[word]), uintBitsToFloat(state_words[word + 1]));
}
@end

@block particles2d_inputs_buffer
layout(binding=2) readonly buffer particles2d_inputs {
    uint inputs_words[];
};
@end

@block particles2d_field_texture
layout(binding=0) uniform texture2D particles2d_field;
layout(binding=0) uniform sampler particles2d_field_sampler;
@end

@cs particles2d_clear_cs
@include_block particles2d_params
@include_block particles2d_settings
layout(local_size_x=1) in;

layout(binding=0) buffer particles2d_state {
    uint state_words[];
};

// Ends every particle of the emitter and the records of its sub-emitters, in the order of the dispatches of the frame, and for a restart numbers the next particle as the first one, as the emitter on the CPU counts the particles it spawned from a restart on.
void main() {
    state_words[kCount] = 0u;
    state_words[kKept] = 0u;
    state_words[kMade] = 0u;
    state_words[kMadeFirst] = 0u;
    state_words[kPrevious] = 0u;
    if (step_births().w != 0u) {
        state_words[kSpawned] = 0u;
        state_words[kSpawnedBefore] = 0u;
    }

    for (uint sub = 0u; sub < state_words[kSubCount]; ++sub) {
        state_words[kTriggerCounts + int(sub) * 2] = 0u;
        state_words[kTriggerCounts + int(sub) * 2 + 1] = 0u;
    }
}
@end

@cs particles2d_plan_cs
@include_block particles2d_settings
layout(local_size_x=1) in;

layout(binding=0) buffer particles2d_state {
    uint state_words[];
};

layout(binding=1) buffer particles2d_arguments {
    uint argument_words[];
};

void main() {
    uint count = state_words[kCount];
    state_words[kPrevious] = count;
    argument_words[kParticleGroups] = (count + 127u) / 128u;
    argument_words[kParticleGroups + 1] = 1u;
    argument_words[kParticleGroups + 2] = 1u;
}
@end

@cs particles2d_simulate_cs
@include_block particles2d_record
@include_block particles2d_params
@include_block particles2d_settings
layout(local_size_x=128) in;

layout(binding=0) buffer particles2d_particles {
    uvec4 particles_list[];
};

layout(binding=1) readonly buffer particles2d_state {
    uint state_words[];
};

@include_block particles2d_inputs_buffer

layout(binding=3) readonly buffer particles2d_collision {
    uint collision_words[];
};

@include_block particles2d_field_texture
@include_block particles2d_reading
@include_block particles2d_noise
@include_block particles2d_field
@include_block particles2d_motion
@include_block particles2d_world
@include_block particles2d_load
@include_block particles2d_store

void main() {
    uint index = gl_GlobalInvocationID.x;
    if (index >= state_words[kCount]) {
        return;
    }

    Particle2D particle = load_particle(index);
    vec2 before = particle.position;
    simulate(particle, step_update.x);
    if (setting_word(kCollisionType) == kCollisionWorld && collision_words[kWorldColumns] > 0u) {
        collide_with_world(particle, before);
    }

    store_particle(index, particle);
}
@end

@cs particles2d_mark_cs
@include_block particles2d_record
@include_block particles2d_params
@include_block particles2d_settings
layout(local_size_x=128) in;

layout(binding=0) readonly buffer particles2d_particles {
    uvec4 particles_list[];
};

@include_block particles2d_state_buffer
@include_block particles2d_inputs_buffer
@include_block particles2d_reading
@include_block particles2d_triggers
@include_block particles2d_load
@include_block particles2d_scan

// Counts the particles of the workgroup that live and the records that they fire for each sub-emitter, which the scan places.
void main() {
    uint index = gl_GlobalInvocationID.x;
    uint group = gl_WorkGroupID.x;
    bool valid = index < state_words[kPrevious];
    Particle2D particle = load_particle(valid ? index : 0u);
    uint total = sum_workgroup(valid && particle.age < particle.lifetime ? 1u : 0u);
    if (gl_LocalInvocationID.x == 0u) {
        state_words[block_of(0, group)] = total;
    }

    int subs = int(setting_word(kSubEmitters));
    for (int sub = 0; sub < subs; ++sub) {
        total = sum_workgroup(fire_count(valid, sub, particle, index, kPhaseStep));
        if (gl_LocalInvocationID.x == 0u) {
            state_words[block_of(sub + 1, group)] = total;
        }
    }
}
@end

@cs particles2d_scan_cs
@include_block particles2d_record
@include_block particles2d_params
@include_block particles2d_settings
layout(local_size_x=128) in;

layout(binding=0) buffer particles2d_state {
    uint state_words[];
};

layout(binding=1) buffer particles2d_arguments {
    uint argument_words[];
};

@include_block particles2d_inputs_buffer
@include_block particles2d_reading
@include_block particles2d_scan

// Turns the sums of the workgroups of each array into where each workgroup starts, the count of the records of each sub-emitter, capped by its room, where a step clears the records that the births of the last step counted, and after a step the particles that the compaction keeps and the ones that the emission makes, in the order of its requests.
void main() {
    uint local = gl_LocalInvocationID.x;
    bool births = step_births().w != 0u;
    uint groups = group_count(births ? state_words[kMade] : state_words[kPrevious]);
    uint per = (groups + 127u) / 128u;
    uint first = min(local * per, groups);
    uint last = min(first + per, groups);
    int subs = int(setting_word(kSubEmitters));
    uint kept = 0u;
    for (int array = births ? 1 : 0; array <= subs; ++array) {
        uint sum = 0u;
        for (uint group = first; group < last; ++group) {
            sum += state_words[block_of(array, group)];
        }

        // The records that the births fire follow the records of the step.
        int counts = kTriggerCounts + (array - 1) * 2;
        uint after = births ? state_words[counts] : 0u;
        uint total;
        uint start = scan_workgroup(sum, total) + after;
        for (uint group = first; group < last; ++group) {
            uint value = state_words[block_of(array, group)];
            state_words[block_of(array, group)] = start;
            start += value;
        }

        if (array == 0) {
            kept = total;
        } else if (local == 0u) {
            int at = int(setting_word(kSubEmitters + 1)) + (array - 1) * kSubEmitterWords;
            state_words[births ? counts + 1 : counts] = min(total, setting_word(at + 7));
            if (!births) {
                state_words[counts + 1] = 0u;
            }
        }
    }

    if (births || local != 0u) {
        return;
    }

    uint room = setting_word(kMaxParticles) - min(kept, setting_word(kMaxParticles));
    uint made_first = min(spawn_counts().x, room);
    uint made = made_first + min(spawn_counts().y, room - made_first);
    uint count = kept + made;
    state_words[kKept] = kept;
    state_words[kMade] = made;
    state_words[kMadeFirst] = made_first;
    state_words[kSpawnedBefore] = state_words[kSpawned];
    state_words[kSpawned] += made;
    state_words[kCount] = count;
    argument_words[kBirthGroups] = group_count(made);
    argument_words[kBirthGroups + 1] = 1u;
    argument_words[kBirthGroups + 2] = 1u;
    argument_words[kLiveGroups] = group_count(count);
    argument_words[kLiveGroups + 1] = 1u;
    argument_words[kLiveGroups + 2] = 1u;
}
@end

@cs particles2d_compact_cs
@include_block particles2d_record
@include_block particles2d_params
@include_block particles2d_settings
layout(local_size_x=128) in;

layout(binding=0) readonly buffer particles2d_from {
    uvec4 particles_list[];
};

layout(binding=3) writeonly buffer particles2d_to {
    uvec4 compacted_list[];
};

@include_block particles2d_state_buffer
@include_block particles2d_inputs_buffer
@include_block particles2d_reading
@include_block particles2d_triggers
@include_block particles2d_load
@include_block particles2d_scan

// Moves the particles that live into the other buffer in the order they were born, and writes the records that they fire for each sub-emitter where the scan placed them.
void main() {
    uint index = gl_GlobalInvocationID.x;
    uint group = gl_WorkGroupID.x;
    bool valid = index < state_words[kPrevious];
    Particle2D particle = load_particle(valid ? index : 0u);
    bool lives = valid && particle.age < particle.lifetime;
    uint total;
    uint place = scan_workgroup(lives ? 1u : 0u, total);
    if (lives) {
        uint to = state_words[block_of(0, group)] + place;
        for (int part = 0; part < 4; ++part) {
            compacted_list[to * 4u + uint(part)] = particles2d_part(particle, part);
        }
    }

    int subs = int(setting_word(kSubEmitters));
    for (int sub = 0; sub < subs; ++sub) {
        uint count = fire_count(valid, sub, particle, index, kPhaseStep);
        uint first = scan_workgroup(count, total) + state_words[block_of(sub + 1, group)];
        if (count > 0u) {
            fire(sub, particle, index, kPhaseStep, first, true, count);
        }
    }
}
@end

@cs particles2d_compact_trails_cs
@include_block particles2d_record
@include_block particles2d_params
@include_block particles2d_settings
layout(local_size_x=128) in;

layout(binding=0) readonly buffer particles2d_particles {
    uvec4 particles_list[];
};

@include_block particles2d_state_buffer
@include_block particles2d_inputs_buffer
@include_block particles2d_reading
@include_block particles2d_scan
@include_block particles2d_trails
@include_block particles2d_load

// Moves the trails of the particles that live with them into the other region of the trails, from the buffer of particles before the compaction.
void main() {
    uint index = gl_GlobalInvocationID.x;
    bool valid = index < state_words[kPrevious];
    Particle2D particle = load_particle(valid ? index : 0u);
    bool lives = valid && particle.age < particle.lifetime;
    uint total;
    uint place = scan_workgroup(lives ? 1u : 0u, total);
    if (!lives) {
        return;
    }

    uint to = state_words[block_of(0, gl_WorkGroupID.x)] + place;
    for (uint point = 0u; point < step_counts().w; ++point) {
        int from_word = trail_word(step_counts().x, index, point);
        int to_word = trail_word(1u - step_counts().x, to, point);
        state_words[to_word] = state_words[from_word];
        state_words[to_word + 1] = state_words[from_word + 1];
    }
}
@end

@cs particles2d_spawn_cs
@include_block particles2d_record
@include_block particles2d_params
@include_block particles2d_settings
layout(local_size_x=128) in;

layout(binding=0) buffer particles2d_particles {
    uvec4 particles_list[];
};

@include_block particles2d_state_buffer
@include_block particles2d_inputs_buffer

layout(binding=3) readonly buffer particles2d_collision {
    uint collision_words[];
};

@include_block particles2d_field_texture
@include_block particles2d_reading
@include_block particles2d_noise
@include_block particles2d_field
@include_block particles2d_motion
@include_block particles2d_world
@include_block particles2d_birth
@include_block particles2d_triggers
@include_block particles2d_store
@include_block particles2d_scan

// Makes the newborn at the place of the emission, in the order of its requests, where each request spreads its particles along its segment and over its seconds, as `Emitter::spawn` does, and moves it for the seconds it lived. The first pass writes the newborn after the particles that the compaction kept, casts the part of the step it lived through the shapes of the world from where it was born and counts the records it fires, and the second pass makes it again from the same seed and writes those records.
void main() {
    uint index = gl_GlobalInvocationID.x;
    uint group = gl_WorkGroupID.x;
    uint made = state_words[kMade];
    bool valid = index < made;
    uint first_made = state_words[kMadeFirst];
    int request = index < first_made ? 0 : 1;
    uint place = request == 0 ? index : index - first_made;
    uint count = request == 0 ? first_made : made - first_made;
    float share = valid ? float(place + 1u) / float(count) : 1.0;
    vec4 segment = spawn_from[request];
    vec4 motion = spawn_motion[request];
    float lived = motion.w + motion.z * (1.0 - share);
    uint seed = hash_word(step_counts().y ^ hash_word(index) ^ 0xB5297A4Du);
    Particle2D particle = spawn_particle(seed, mix(segment.xy, segment.zw, share), motion.xy, spawn_tint[request], state_words[kSpawnedBefore] + index, spawn_cycle[request]);
    vec2 start = particle.position;
    if (lived > 0.0) {
        simulate(particle, lived);
    }

    uint born = state_words[kKept] + index;
    bool records = step_births().w != 0u;
    if (valid && !records) {
        Particle2D placed = particle;
        if (setting_word(kCollisionType) == kCollisionWorld && collision_words[kWorldColumns] > 0u) {
            collide_with_world(placed, start);
        }

        store_particle(born, placed);
    }

    int subs = int(setting_word(kSubEmitters));
    for (int sub = 0; sub < subs; ++sub) {
        uint fired = fire_count(valid, sub, particle, index, kPhaseBirth);
        uint total;
        uint first = scan_workgroup(fired, total);
        if (!records && gl_LocalInvocationID.x == 0u) {
            state_words[block_of(sub + 1, group)] = total;
        } else if (records && fired > 0u) {
            fire(sub, particle, index, kPhaseBirth, first + state_words[block_of(sub + 1, group)], true, fired);
        }
    }
}
@end

@cs particles2d_burst_plan_cs
@include_block particles2d_params
@include_block particles2d_settings
layout(local_size_x=1) in;

layout(binding=0) buffer particles2d_state {
    uint state_words[];
};

layout(binding=1) buffer particles2d_arguments {
    uint argument_words[];
};

// Plans a burst that the app asks for between two steps after the particles that live, as many as the room takes, which the spawn makes as it makes the emission of a step. The records that the last step fired went to the sub-emitters already, so the burst starts the records of its sub-emitters again.
void main() {
    uint capacity = step_births().z;
    uint count = state_words[kCount];
    uint made = min(spawn_counts().x, capacity - min(count, capacity));
    state_words[kKept] = count;
    state_words[kMade] = made;
    state_words[kMadeFirst] = made;
    state_words[kSpawnedBefore] = state_words[kSpawned];
    state_words[kSpawned] += made;
    state_words[kCount] = count + made;
    for (uint sub = 0u; sub < state_words[kSubCount]; ++sub) {
        state_words[kTriggerCounts + int(sub) * 2] = 0u;
        state_words[kTriggerCounts + int(sub) * 2 + 1] = 0u;
    }

    argument_words[kBirthGroups] = (made + 127u) / 128u;
    argument_words[kBirthGroups + 1] = 1u;
    argument_words[kBirthGroups + 2] = 1u;
    argument_words[kLiveGroups] = (count + made + 127u) / 128u;
    argument_words[kLiveGroups + 1] = 1u;
    argument_words[kLiveGroups + 2] = 1u;
}
@end

@cs particles2d_births_plan_cs
@include_block particles2d_params
@include_block particles2d_settings
layout(local_size_x=1) in;

layout(binding=0) buffer particles2d_state {
    uint state_words[];
};

layout(binding=1) buffer particles2d_arguments {
    uint argument_words[];
};

layout(binding=2) readonly buffer particles2d_parent {
    uint parent_words[];
};

// Plans the births of a sub-emitter from the records of its parent, which the step and the births of the parent wrote, as many as its room takes. The records that its own step fired went to its sub-emitters already, so its births start the records of its sub-emitters again.
void main() {
    uint capacity = step_births().z;
    uint records = min(parent_words[step_births().x] + parent_words[step_births().x + 1u], capacity);
    uint count = state_words[kCount];
    uint made = min(records, capacity - min(count, capacity));
    state_words[kKept] = count;
    state_words[kMade] = made;
    state_words[kMadeFirst] = made;
    state_words[kSpawnedBefore] = state_words[kSpawned];
    state_words[kSpawned] += made;
    state_words[kCount] = count + made;
    for (uint sub = 0u; sub < state_words[kSubCount]; ++sub) {
        state_words[kTriggerCounts + int(sub) * 2] = 0u;
    }

    argument_words[kBirthGroups] = (made + 127u) / 128u;
    argument_words[kBirthGroups + 1] = 1u;
    argument_words[kBirthGroups + 2] = 1u;
    argument_words[kLiveGroups] = (count + made + 127u) / 128u;
    argument_words[kLiveGroups + 1] = 1u;
    argument_words[kLiveGroups + 2] = 1u;
}
@end

@cs particles2d_births_cs
@include_block particles2d_record
@include_block particles2d_params
@include_block particles2d_settings
layout(local_size_x=128) in;

layout(binding=0) buffer particles2d_particles {
    uvec4 particles_list[];
};

@include_block particles2d_state_buffer
@include_block particles2d_inputs_buffer

layout(binding=3) readonly buffer particles2d_parent {
    uint parent_words[];
};

@include_block particles2d_field_texture
@include_block particles2d_reading
@include_block particles2d_noise
@include_block particles2d_field
@include_block particles2d_motion
@include_block particles2d_birth
@include_block particles2d_triggers
@include_block particles2d_store
@include_block particles2d_scan

// Makes the particles that the records of the parent ask for, each where its record places it with the velocity and the tint it passes on, and moves it for the seconds the record says it lived, as `Emitter::trigger` spawns them. The first pass writes the newborn after the particles of the sub-emitter and counts the records it fires, and the second pass makes it again from the same seed and writes those records.
void main() {
    uint index = gl_GlobalInvocationID.x;
    uint group = gl_WorkGroupID.x;
    bool valid = index < state_words[kMade];
    int record = int(step_births().y) + int(valid ? index : 0u) * kTriggerWords;
    vec2 where = vec2(uintBitsToFloat(parent_words[record]), uintBitsToFloat(parent_words[record + 1]));
    vec2 inherited = vec2(uintBitsToFloat(parent_words[record + 2]), uintBitsToFloat(parent_words[record + 3]));
    vec4 tint = unpack_color(parent_words[record + 4]);
    float lived = uintBitsToFloat(parent_words[record + 5]);
    uint seed = hash_word(step_counts().y ^ hash_word(index) ^ 0x68E31DA4u);
    Particle2D particle = spawn_particle(seed, where, inherited, tint, state_words[kSpawnedBefore] + index, spawn_cycle.x);
    if (lived > 0.0) {
        simulate(particle, lived);
    }

    bool records = step_births().w != 0u;
    if (valid && !records) {
        store_particle(state_words[kKept] + index, particle);
    }

    int subs = int(setting_word(kSubEmitters));
    for (int sub = 0; sub < subs; ++sub) {
        uint fired = fire_count(valid, sub, particle, index, kPhaseBirth);
        uint total;
        uint first = scan_workgroup(fired, total);
        if (!records && gl_LocalInvocationID.x == 0u) {
            state_words[block_of(sub + 1, group)] = total;
        } else if (records && fired > 0u) {
            fire(sub, particle, index, kPhaseBirth, first + state_words[block_of(sub + 1, group)], true, fired);
        }
    }
}
@end

@cs particles2d_sample_cs
@include_block particles2d_record
@include_block particles2d_params
@include_block particles2d_settings
layout(local_size_x=128) in;

layout(binding=0) buffer particles2d_particles {
    uvec4 particles_list[];
};

@include_block particles2d_state_buffer
@include_block particles2d_inputs_buffer
@include_block particles2d_reading
@include_block particles2d_trails
@include_block particles2d_load

// Writes where each particle is at the slot of the ring of its trail and counts the point, as `Emitter::sampleTrails` does once the clock of the trails passes the time between two points.
void main() {
    uint index = gl_GlobalInvocationID.x;
    if (index >= state_words[kCount]) {
        return;
    }

    Particle2D particle = load_particle(index);
    int word = trail_word(step_counts().x, index, step_counts().z);
    state_words[word] = floatBitsToUint(particle.position.x);
    state_words[word + 1] = floatBitsToUint(particle.position.y);
    uint points = min(((particle.flags >> kTrailShift) & 0xFFu) + 1u, step_counts().w);
    particles_list[index * 4u + 3u].w = (particle.flags & ~(0xFFu << kTrailShift)) | (points << kTrailShift);
}
@end

@cs particles2d_finish_cs
@include_block particles2d_record
@include_block particles2d_params
@include_block particles2d_settings
layout(local_size_x=1) in;

layout(binding=0) readonly buffer particles2d_state {
    uint state_words[];
};

layout(binding=1) buffer particles2d_arguments {
    uint argument_words[];
};

@include_block particles2d_inputs_buffer
@include_block particles2d_reading

// Writes the draw records of the sprites, the lights and the trails of the live particles and the workgroups of the dispatches that write them.
void main() {
    uint count = state_words[kCount];
    uint shown = min(setting_word(kLights), count);
    argument_words[kSpriteDraw] = 4u;
    argument_words[kSpriteDraw + 1] = count;
    argument_words[kSpriteDraw + 2] = 0u;
    argument_words[kSpriteDraw + 3] = 0u;
    argument_words[kLightDraw] = 4u;
    argument_words[kLightDraw + 1] = shown;
    argument_words[kLightDraw + 2] = 0u;
    argument_words[kLightDraw + 3] = 0u;
    argument_words[kTrailDraw] = count * setting_word(kTrailLength) * 18u;
    argument_words[kTrailDraw + 1] = 1u;
    argument_words[kTrailDraw + 2] = 0u;
    argument_words[kTrailDraw + 3] = 0u;
    argument_words[kTrailDraw + 4] = 0u;
    argument_words[kLightGroups] = (shown + 63u) / 64u;
    argument_words[kLightGroups + 1] = 1u;
    argument_words[kLightGroups + 2] = 1u;
    argument_words[kLiveGroups] = (count + 127u) / 128u;
    argument_words[kLiveGroups + 1] = 1u;
    argument_words[kLiveGroups + 2] = 1u;
}
@end

@block particles2d_draw
// Rounds halves away from zero, as `std::round` does.
float round_away(float value) {
    return sign(value) * floor(abs(value) + 0.5);
}

vec2 round_away(vec2 value) {
    return vec2(round_away(value.x), round_away(value.y));
}

// The entry of the table of frames that the particle shows, as `Emitter::frameAt` picks it, where each entry holds the source as four 16-bit shares of the texture in two words and the word of the flips, the range of the source and the shortening of the tilt of a sprite, and an emitter without frames keeps one entry for the whole texture.
int frame_entry(Particle2D particle, float life) {
    uint count = setting_word(kFrames);
    int first = int(setting_word(kFrames + 1));
    if (count == 0u) {
        return first;
    }

    uint played = uint(particle.age * setting(kFrameRate));
    uint mode = setting_word(kFrameMode);
    uint frame = mode == 0u ? min(uint(life * float(count)), count - 1u) : (mode == 1u ? played % count : (mode == 2u ? (particle.frame + played) % count : particle.frame % count));
    return first + int(frame) * 3;
}
@end

@cs particles2d_instances_cs
@include_block particles2d_record
@include_block particles2d_params
@include_block particles2d_settings
layout(local_size_x=128) in;

layout(binding=0) readonly buffer particles2d_particles {
    uvec4 particles_list[];
};

layout(binding=1) readonly buffer particles2d_state {
    uint state_words[];
};

@include_block particles2d_inputs_buffer

layout(binding=3) writeonly buffer particles2d_instances {
    uint instance_words[];
};

@include_block particles2d_reading
@include_block particles2d_load
@include_block particles2d_draw

// Writes the sprite of each particle as the sprite program reads it, as `Emitter::spriteAt` makes it: its size along the curve, stretched along its motion, turned with its motion and snapped to the steps and the pixel grid, the newest first when the emitter draws them so.
void main() {
    uint drawn = gl_GlobalInvocationID.x;
    uint count = state_words[kCount];
    if (drawn >= count) {
        return;
    }

    Particle2D particle = load_particle(has_flag(kNewestFirst) ? count - 1u - drawn : drawn);
    float life = life_of(particle);
    float size = size_at(particle, life);
    vec2 heading = particle.velocity;
    float angle = particle.rotation;
    if (has_flag(kAlignToVelocity) && (heading.x != 0.0 || heading.y != 0.0)) {
        angle += atan(heading.y, heading.x);
    }

    float rotation_step = setting(kRotationStep);
    if (rotation_step > 0.0) {
        angle = round_away(angle / rotation_step) * rotation_step;
    }

    float width = size * particle.aspect;
    if (setting(kStretch) > 0.0) {
        width += length(heading) * abs(ease_down(kSpeedCurve, kHasSpeedCurve, life)) * setting(kStretch);
    }

    vec2 at = place_on_plane(step_origin.xy + particle.position);
    float snap = setting(kPixelSnap);
    if (snap > 0.0) {
        at = round_away(at / snap) * snap;
    }

    int entry = frame_entry(particle, life);
    int word = int(drawn) * 12;
    instance_words[word] = floatBitsToUint(at.x);
    instance_words[word + 1] = floatBitsToUint(at.y);
    instance_words[word + 2] = floatBitsToUint(width);
    instance_words[word + 3] = floatBitsToUint(size);
    instance_words[word + 4] = setting_word(entry);
    instance_words[word + 5] = setting_word(entry + 1);
    instance_words[word + 6] = packUnorm4x8(particle_color(particle));
    instance_words[word + 7] = 0u;
    instance_words[word + 8] = floatBitsToUint(angle);
    instance_words[word + 9] = setting_word(entry + 2);
    instance_words[word + 10] = floatBitsToUint(0.5);
    instance_words[word + 11] = floatBitsToUint(0.5);
}
@end

@cs particles2d_lights_cs
@include_block particles2d_record
@include_block particles2d_params
@include_block particles2d_settings
layout(local_size_x=64) in;

layout(binding=0) readonly buffer particles2d_particles {
    uvec4 particles_list[];
};

layout(binding=1) readonly buffer particles2d_state {
    uint state_words[];
};

@include_block particles2d_inputs_buffer

layout(binding=3) writeonly buffer particles2d_lights {
    uint light_words[];
};

@include_block particles2d_reading
@include_block particles2d_load

// Writes the lights of the particles, spread evenly over them as `Emitter::drawLights` picks them, each a copy of the light of the emitter at the place of its particle with the color of the particle, whose alpha scales the intensity, so a particle that faded out gives no light.
void main() {
    uint light = gl_GlobalInvocationID.x;
    uint count = state_words[kCount];
    uint shown = min(setting_word(kLights), count);
    if (light >= shown) {
        return;
    }

    // The place of the light among the particles is light times count over shown, which the parts of the quotient keep within 32 bits.
    uint index = light * (count / shown) + light * (count % shown) / shown;
    Particle2D particle = load_particle(index);
    vec4 color = particle_color(particle);
    vec2 at = place_on_plane(step_origin.xy + particle.position);
    float radius = setting(kLights + 1) * step_place.z;
    float energy = setting(kLights + 2) * color.a;
    int word = int(light) * 36;
    for (int copied = 0; copied < 36; ++copied) {
        light_words[word + copied] = setting_word(kLightRecord + copied);
    }

    light_words[word] = floatBitsToUint(at.x);
    light_words[word + 1] = floatBitsToUint(at.y);
    light_words[word + 2] = floatBitsToUint(radius);
    light_words[word + 3] = floatBitsToUint(radius);
    light_words[word + 4] = floatBitsToUint(color.r * energy);
    light_words[word + 5] = floatBitsToUint(color.g * energy);
    light_words[word + 6] = floatBitsToUint(color.b * energy);
    light_words[word + 16] = floatBitsToUint(at.x);
    light_words[word + 17] = floatBitsToUint(at.y);
}
@end

@cs particles2d_trails_cs
@include_block particles2d_record
@include_block particles2d_params
@include_block particles2d_settings
layout(local_size_x=128) in;

layout(binding=0) readonly buffer particles2d_particles {
    uvec4 particles_list[];
};

layout(binding=1) readonly buffer particles2d_state {
    uint state_words[];
};

@include_block particles2d_inputs_buffer

layout(binding=3) writeonly buffer particles2d_vertices {
    uint vertex_words[];
};

@include_block particles2d_reading
@include_block particles2d_load
@include_block particles2d_trails

// The width and the color of a trail at a place from its head at 0 to its tail at 1, as `Ribbon::draw` gives them.
float trail_width(float place) {
    return mix(setting(kTrailWidths), setting(kTrailWidths + 1), place) * step_place.z;
}

vec4 trail_color(float place) {
    int count = int(setting_word(kTrailColors));
    int first = int(setting_word(kTrailColors + 1));
    if (count == 1) {
        return color_of(first);
    }

    float scaled = clamp(place, 0.0, 1.0) * float(count - 1);
    int index = min(int(scaled), count - 2);
    return mix(color_of(first + 4 * index), color_of(first + 4 * index + 4), scaled - float(index));
}

void write_vertex(int vertex, vec2 position, vec2 uv, vec4 color) {
    int word = vertex * 5;
    vertex_words[word] = floatBitsToUint(position.x);
    vertex_words[word + 1] = floatBitsToUint(position.y);
    vertex_words[word + 2] = floatBitsToUint(uv.x);
    vertex_words[word + 3] = floatBitsToUint(uv.y);
    vertex_words[word + 4] = packUnorm4x8(color);
}

// The point of the ribbon of a particle, from the particle at 0 through the points of its trail, the newest first. The points past its trail lie on its last point, so their triangles cover nothing, and the point right behind the head lies on the head while it is nearer than the ribbon is wide, as `Ribbon::draw` leaves it out.
vec2 ribbon_point(uint index, vec2 head, uint points, bool crowded, uint point) {
    uint kept = min(point, points);
    if (kept == 0u || (crowded && kept == 1u)) {
        return head;
    }

    uint length_value = step_counts().w;
    uint slot = (step_counts().z + length_value - (kept - 1u)) % length_value;
    return place_on_plane(step_origin.xy + trail_point(step_counts().x, index, slot));
}

// Writes the ribbon of the trail of each particle as four vertices for each point across the ribbon, which turns across the direction from the point after to the point before, and whose outer two fade the edges over one pixel of the canvas.
void main() {
    uint index = gl_GlobalInvocationID.x;
    if (index >= state_words[kCount]) {
        return;
    }

    Particle2D particle = load_particle(index);
    uint length_value = step_counts().w;
    uint points = (particle.flags >> kTrailShift) & 0xFFu;
    vec4 tint = particle_color(particle);
    float pixel = step_origin.z;
    vec2 head = place_on_plane(step_origin.xy + particle.position);
    bool crowded = points > 1u && distance(head, ribbon_point(index, head, points, false, 1u)) < trail_width(0.0);
    for (uint point = 0u; point <= length_value; ++point) {
        vec2 at = ribbon_point(index, head, points, crowded, point);
        vec2 before = ribbon_point(index, head, points, crowded, point == 0u ? 0u : point - 1u);
        vec2 after = ribbon_point(index, head, points, crowded, point + 1u);
        vec2 toward = before - after;
        vec2 across = dot(toward, toward) > 0.0 ? normalize(vec2(-toward.y, toward.x)) : vec2(0.0);
        uint kept = min(point, points);
        float place = crowded && kept == 1u ? 0.0 : float(kept) / float(length_value);
        float half_width = trail_width(place) * 0.5;
        float inner = max(half_width - pixel * 0.5, 0.0);
        float outer = half_width + pixel * 0.5;
        vec4 color = trail_color(place) * tint;

        // A ribbon thinner than a pixel keeps its coverage in the alpha of its core.
        vec4 core = vec4(color.rgb, color.a * min(half_width * 2.0 / pixel, 1.0));
        vec4 edge = vec4(color.rgb, 0.0);
        int vertex = int((index * (length_value + 1u) + point) * 4u);
        write_vertex(vertex, at + across * outer, vec2(place, 0.0), edge);
        write_vertex(vertex + 1, at + across * inner, vec2(place, 0.0), core);
        write_vertex(vertex + 2, at - across * inner, vec2(place, 1.0), core);
        write_vertex(vertex + 3, at - across * outer, vec2(place, 1.0), edge);
    }
}
@end

@program particles2d_clear particles2d_clear_cs
@program particles2d_plan particles2d_plan_cs
@program particles2d_simulate particles2d_simulate_cs
@program particles2d_mark particles2d_mark_cs
@program particles2d_scan particles2d_scan_cs
@program particles2d_compact particles2d_compact_cs
@program particles2d_compact_trails particles2d_compact_trails_cs
@program particles2d_spawn particles2d_spawn_cs
@program particles2d_burst_plan particles2d_burst_plan_cs
@program particles2d_births_plan particles2d_births_plan_cs
@program particles2d_births particles2d_births_cs
@program particles2d_sample particles2d_sample_cs
@program particles2d_finish particles2d_finish_cs
@program particles2d_instances particles2d_instances_cs
@program particles2d_lights particles2d_lights_cs
@program particles2d_trails particles2d_trails_cs
