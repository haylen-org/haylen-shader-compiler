// A raw shader of 3D for test G3D-041: a hologram whose bands of light scroll up through its mesh with the time of the world, brighter at the rim where the surface turns away from the camera, drawn blended in its own light.
@include haylen/3d/raw3d.glsl

@vs hologram_vs
@include_block haylen_raw3d_vertex

in vec3 position;
in vec3 normal;

out vec3 hologram_world_position;
out vec3 hologram_object_position;
out vec3 hologram_normal;

void main() {
    mat4 model = haylen_raw_model();
    vec3 moved = position;
    vec3 turned = normal;
    vec3 tangent = vec3(0.0);
    haylen_deform(false, moved, turned, tangent);
    hologram_world_position = (model * vec4(moved, 1.0)).xyz;
    hologram_object_position = position;
    hologram_normal = normalize(haylen_normal_matrix(model) * turned);
    vec3 previous = (haylen_raw_previous_model() * vec4(moved, 1.0)).xyz;
    gl_Position = haylen_raw_clip(hologram_world_position, previous);
}
@end

@fs hologram_fs
@include_block haylen_raw3d_fragment

// The color of the light in linear light with its strength, and the bands in lines per meter with their speed in meters per second.
layout(binding=6) uniform hologram_material {
    vec4 hologram_color;
    vec4 hologram_bands;
};

in vec3 hologram_world_position;
in vec3 hologram_object_position;
in vec3 hologram_normal;

void main() {
    float band = fract(hologram_world_position.y * hologram_bands.x - haylen_raw_time() * hologram_bands.y);
    float line = smoothstep(0.0, 0.15, band) * (1.0 - smoothstep(0.55, 0.7, band));
    vec3 eye = normalize(haylen_raw_eye() - hologram_world_position);
    float rim = 1.0 - abs(dot(normalize(hologram_normal), eye));
    float alpha = clamp(0.12 + line * 0.45 + rim * rim * 0.6, 0.0, 1.0);
    haylen_raw_write(vec4(hologram_color.rgb * hologram_color.a, alpha), hologram_world_position, hologram_object_position, hologram_normal);
}
@end

@program raw3d hologram_vs hologram_fs
