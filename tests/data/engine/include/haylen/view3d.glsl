// The functions that the programs of the effects of 3D views read the G-buffer of a view with. A program takes the numbers of `ViewEffect3D::Reconstruction` in a uniform block of its own as four rows in their order, the size, the projection, the offsets and the depth, and passes them on, and every pixel it names is a point of the framebuffer, as `gl_FragCoord` gives it.
@block haylen_view3d
// Folds a normal of length 1 onto an octahedron and that onto a square from 0 to 1, which the image of normals of the G-buffer keeps in its red and green channels.
vec2 haylen_fold_normal(vec3 n) {
    vec3 a = n / (abs(n.x) + abs(n.y) + abs(n.z));
    vec2 folded = a.xy;
    if (a.z < 0.0) {
        vec2 side = vec2(a.x >= 0.0 ? 1.0 : -1.0, a.y >= 0.0 ? 1.0 : -1.0);
        folded = (1.0 - abs(a.yx)) * side;
    }
    return folded * 0.5 + 0.5;
}

// Unfolds a normal of the world from the red and green channels of the image of normals.
vec3 haylen_unfold_normal(vec2 folded) {
    vec2 e = folded * 2.0 - 1.0;
    vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    float t = max(-n.z, 0.0);
    n.x += n.x >= 0.0 ? -t : t;
    n.y += n.y >= 0.0 ? -t : t;
    return normalize(n);
}

// The distance along the camera of the point whose depth the depth image holds, positive in front of the camera: through the projection, or through the logarithm of logarithmic depth.
float haylen_view_distance(float depth, vec4 size, vec4 offsets, vec4 numbers) {
    if (size.w > 0.5) {
        float spread = numbers.z > 0.5 ? 1.0 - depth : depth;
        return exp2(spread / numbers.y) / numbers.x;
    }
    float clip_depth = (depth - numbers.w) / numbers.z;
    return -(numbers.y - clip_depth * offsets.w) / (clip_depth * offsets.z - numbers.x);
}

// The point in the space of the camera that a pixel shows at a depth of the depth image, with the camera looking along negative z.
vec3 haylen_view_position(vec2 pixel, float depth, vec4 size, vec4 projection, vec4 offsets, vec4 numbers) {
    float z = -haylen_view_distance(depth, size, offsets, numbers);
    vec2 device = pixel / size.xy * 2.0 - 1.0;
    if (size.z < 0.5) {
        device.y = -device.y;
    }
    float w = offsets.z * z + offsets.w;
    return vec3((device.x * w - projection.z * z - offsets.x) / projection.x, (device.y * w - projection.w * z - offsets.y) / projection.y, z);
}

// The pixel of the framebuffer where a point in the space of the camera lands.
vec2 haylen_view_pixel(vec3 point, vec4 size, vec4 projection, vec4 offsets) {
    float w = offsets.z * point.z + offsets.w;
    vec2 device = vec2(projection.x * point.x + projection.z * point.z + offsets.x, projection.y * point.y + projection.w * point.z + offsets.y) / w;
    if (size.z < 0.5) {
        device.y = -device.y;
    }
    return (device * 0.5 + 0.5) * size.xy;
}
@end
