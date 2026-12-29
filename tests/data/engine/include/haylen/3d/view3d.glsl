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

// The depth that logarithmic depth writes for a distance along the camera, with the numbers of the logarithmic depth of the view: 1 over its near distance, 1 over the base 2 logarithm of its far distance over its near one, 1 when depth is reversed and 1 over its far distance. It grows with the logarithm of the distance from 0 at the near plane to 1 at the far plane, so its steps keep one share of the distance at every distance. Reversed depth runs from 1 at the near plane to 0 at the far plane and takes the logarithm of the far distance over the distance itself, so the far depths, which lie close to 0, keep the fine steps of floats there instead of the rounding of a subtraction from 1.
float haylen_log_depth(float distance, vec4 numbers) {
    if (numbers.z > 0.5) {
        return clamp(-log2(distance * numbers.w) * numbers.y, 0.0, 1.0);
    }
    return min(log2(max(distance * numbers.x, 1.0)) * numbers.y, 1.0);
}

// The distance along the camera of a fragment of logarithmic depth, from its position in the framebuffer, as the numbers of the view give it: the first plus the second over the w of the position, which holds the reciprocal of the w of clip space that grows with the distance. Every program that draws a surface rasterizes its position alike, while an output that the vertex stage interpolates may reach each program with other roundings, so a depth prepass and the draws that test against it write one depth.
float haylen_fragment_distance(vec4 position, vec4 numbers) {
    return numbers.x + numbers.y / position.w;
}

// The point in the space of the camera that a pixel shows at a depth of the depth image, with the camera looking along negative z.
vec3 haylen_view_position(vec2 pixel, float depth, vec4 size, vec4 projection, vec4 offsets, vec4 numbers) {
    float z = -haylen_view_distance(depth, size, offsets, numbers);
    vec2 device = pixel / size.xy * 2.0 - 1.0;
    device.y = -device.y;
    float w = offsets.z * z + offsets.w;
    return vec3((device.x * w - projection.z * z - offsets.x) / projection.x, (device.y * w - projection.w * z - offsets.y) / projection.y, z);
}

// The pixel of the framebuffer where a point in the space of the camera lands.
vec2 haylen_view_pixel(vec3 point, vec4 size, vec4 projection, vec4 offsets) {
    float w = offsets.z * point.z + offsets.w;
    vec2 device = vec2(projection.x * point.x + projection.z * point.z + offsets.x, projection.y * point.y + projection.w * point.z + offsets.y) / w;
    device.y = -device.y;
    return (device * 0.5 + 0.5) * size.xy;
}
@end
