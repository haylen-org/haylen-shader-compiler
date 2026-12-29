// A raw shader of 3D for test G3D-041: two balls that melt into one blob and part again with the time of the world, which each pass marches its rays to inside a box, shaded by a light of its own and writing the depth of the blob, so the blob hides behind and in front of other surfaces where it lies, casts its shadow and takes outlines and the ambient occlusion of its view.
@include haylen/3d/raw3d.glsl

@vs blob_vs
@include_block haylen_raw3d_vertex

in vec3 position;

out vec3 blob_world_position;

void main() {
    blob_world_position = (haylen_raw_model() * vec4(position, 1.0)).xyz;
    vec3 previous = (haylen_raw_previous_model() * vec4(position, 1.0)).xyz;
    gl_Position = haylen_raw_clip(blob_world_position, previous);
}
@end

@fs blob_fs
@include_block haylen_raw3d_fragment

// The color in linear light, the middle of the blob in the world with the radius of its balls in meters, and how far each ball swings from the middle along x in meters, how fast in turns per second and how softly the balls melt together in meters.
layout(binding=6) uniform blob_material {
    vec4 blob_color;
    vec4 blob_center;
    vec4 blob_motion;
};

// The distance from a point to the blob: the two balls joined by a smooth minimum that rounds the neck between them.
float blob_distance(vec3 point) {
    float swing = blob_motion.x * (0.55 + 0.45 * sin(haylen_raw_time() * blob_motion.y * 6.2831853));
    vec3 offset = vec3(swing, 0.0, 0.0);
    float left = length(point - blob_center.xyz + offset) - blob_center.w;
    float right = length(point - blob_center.xyz - offset) - blob_center.w;
    float blend = clamp(0.5 + 0.5 * (right - left) / blob_motion.z, 0.0, 1.0);
    return mix(right, left, blend) - blob_motion.z * blend * (1.0 - blend);
}

// The normal of the blob at a point, the gradient of its distance.
vec3 blob_normal(vec3 point) {
    vec2 delta = vec2(1e-3, 0.0);
    return normalize(vec3(blob_distance(point + delta.xyy) - blob_distance(point - delta.xyy), blob_distance(point + delta.yxy) - blob_distance(point - delta.yxy), blob_distance(point + delta.yyx) - blob_distance(point - delta.yyx)));
}

in vec3 blob_world_position;

void main() {
    vec3 ray = haylen_raw_ray(blob_world_position);
    vec3 point = blob_world_position;
    float gap = 1.0;
    for (int march = 0; march < 96 && gap > 1e-4; ++march) {
        gap = blob_distance(point);
        point += ray * gap;
    }

    if (gap > 1e-3) {
        discard;
    }

    // A key light from above and the front left and a cool fill from below shade the blob, since a raw shader draws without the lights of its world.
    vec3 normal = blob_normal(point);
    float key = max(dot(normal, normalize(vec3(-0.4, 1.0, 0.5))), 0.0);
    float fill = 0.5 + 0.5 * normal.y;
    vec3 light = blob_color.rgb * (0.25 * fill + 0.85 * key);
    haylen_raw_depth(point);
    haylen_raw_write(vec4(light, 1.0), point, point, normal);
}
@end

@program raw3d blob_vs blob_fs

@variants raw3d (fragdepth) [logdepth]
@variants raw3d (gbuffer) [motion] (fragdepth) [logdepth]
@variants raw3d (outline) (fragdepth) [logdepth]
@variants raw3d (caster) [depthmoments] (fragdepth)
