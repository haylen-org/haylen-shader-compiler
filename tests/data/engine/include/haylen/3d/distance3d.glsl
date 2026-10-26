// The fields of signed distances of 3D, shapes that no mesh holds, given at each point of the world by its distance in meters to their surface, negative inside them. The block `haylen_distance3d` holds the distances of the common shapes and the ways to join them, and the block `haylen_march3d` marches a ray through the field that a source defines as `float haylen_distance(vec3 point)` before it pastes the block, so a surface shader that writes its depth draws the field inside a simple mesh around it, as the guide of surface shaders shows.
@block haylen_distance3d
// The distance to a sphere of a radius around the origin.
float haylen_sdf_sphere(vec3 point, float radius) {
    return length(point) - radius;
}

// The distance to a box around the origin of the half sizes along its axes.
float haylen_sdf_box(vec3 point, vec3 half_size) {
    vec3 outside = abs(point) - half_size;
    return length(max(outside, 0.0)) + min(max(outside.x, max(outside.y, outside.z)), 0.0);
}

// The distance to a box around the origin of the half sizes whose edges round over the radius.
float haylen_sdf_round_box(vec3 point, vec3 half_size, float radius) {
    return haylen_sdf_box(point, half_size - radius) - radius;
}

// The distance to a capsule of the radius around the segment from one point to another.
float haylen_sdf_capsule(vec3 point, vec3 from, vec3 to, float radius) {
    vec3 along = to - from;
    float share = clamp(dot(point - from, along) / max(dot(along, along), 1e-12), 0.0, 1.0);
    return length(point - from - along * share) - radius;
}

// The distance to a cylinder around the y axis of the half height and the radius.
float haylen_sdf_cylinder(vec3 point, float half_height, float radius) {
    vec2 outside = abs(vec2(length(point.xz), point.y)) - vec2(radius, half_height);
    return min(max(outside.x, outside.y), 0.0) + length(max(outside, 0.0));
}

// The distance to a torus around the y axis whose ring has the radius of the first number and whose tube has the radius of the second.
float haylen_sdf_torus(vec3 point, vec2 radii) {
    vec2 across = vec2(length(point.xz) - radii.x, point.y);
    return length(across) - radii.y;
}

// The distance to the plane of the normal of length 1 at the height along it, positive on the side the normal faces.
float haylen_sdf_plane(vec3 point, vec3 normal, float height) {
    return dot(point, normal) - height;
}

// The shape of both fields, of the space of the first without the second, and of the space that both share.
float haylen_sdf_union(float first, float second) {
    return min(first, second);
}

float haylen_sdf_subtract(float first, float second) {
    return max(first, -second);
}

float haylen_sdf_intersect(float first, float second) {
    return max(first, second);
}

// The shape of both fields with the seam between them filled over the distance in meters, as clay that melts together.
float haylen_sdf_smooth_union(float first, float second, float blend) {
    float share = clamp(0.5 + 0.5 * (second - first) / max(blend, 1e-6), 0.0, 1.0);
    return mix(second, first, share) - blend * share * (1.0 - share);
}
@end

@block haylen_march3d
// The most steps that a ray takes, each as long as the distance to the field, so a ray that grazes a surface for long gives up before it reaches it.
const int kHaylenMarchSteps = 128;

// Where a ray that marches through the field ends: whether it reached the surface of the field, the point where it stopped and how far it went along its direction.
struct HaylenMarch {
    bool hit;
    vec3 point;
    float distance;
};

// Marches a ray from the origin along the direction of length 1 for at most the distance in meters, each step as long as the distance to the field, and stops where the field lies closer than a ten thousandth of the way it went.
HaylenMarch haylen_march(vec3 origin, vec3 direction, float max_distance) {
    HaylenMarch result = HaylenMarch(false, origin, 0.0);
    for (int index = 0; index < kHaylenMarchSteps; ++index) {
        result.point = origin + direction * result.distance;
        float gap = haylen_distance(result.point);
        if (gap < 1e-4 * max(result.distance, 1.0)) {
            result.hit = true;
            return result;
        }

        result.distance += gap;
        if (result.distance > max_distance) {
            return result;
        }
    }
    return result;
}

// The normal of the field at a point of its surface, from the differences of its distance at four points of a tetrahedron around it, the size of the step apart.
vec3 haylen_distance_normal(vec3 point, float step_size) {
    vec2 offset = vec2(1.0, -1.0) * step_size;
    vec3 gradient = offset.xyy * haylen_distance(point + offset.xyy) + offset.yyx * haylen_distance(point + offset.yyx) + offset.yxy * haylen_distance(point + offset.yxy) + offset.xxx * haylen_distance(point + offset.xxx);
    return normalize(gradient);
}
@end
