// The shadows of the lights of 3D views that cast them as stencil volumes or onto a plane, which mark the pixels of a view in their shadow in a stencil image and then hold back the light there through the channel of the occlusion image of the light. The program `screenshadows3d_depth` copies the depth of the G-buffer into the depth of the stencil image, `screenshadows3d_volume` draws the shadow volume of a mesh, whose faces that look away from the light move away from it, so that the back faces of the volumes behind the surface of a pixel count up in the stencil and their front faces there count down, and `screenshadows3d` writes the value of its settings into the channels of its pipeline, wherever the stencil test of its pipeline lets it, on a plane only where the pixel shows the plane. Every program also compiles with `stereo` for a view of two eyes, which marks and lowers the shadows of both eyes at once in passes of two views into the layers of its images, each eye through its own numbers, matrices and plane.
@feature logdepth HAYLEN_LOG_DEPTH
@include haylen/3d/stereo3d.glsl
@include haylen/3d/view3d.glsl

@fs screenshadows3d_depth_fs
@include_block haylen_stereo3d
@sample_type depth_image depth
@sampler_type depth_sampler nonfiltering
layout(binding=0) uniform haylen_layer_texture depth_image;
layout(binding=0) uniform sampler depth_sampler;

void main() {
    gl_FragDepth = texelFetch(haylen_layer_sampler(depth_image, depth_sampler), haylen_layer_texel(ivec2(gl_FragCoord.xy)), 0).r;
}
@end

@fs screenshadows3d_fs
@include_block haylen_stereo3d

// The numbers of the view that place its pixels in the space of its camera, the plane that a planar shadow falls on in the space of the camera, its normal and the fourth number of its equation, and the settings: the value to write, 1 to write only where the pixel shows the plane and the depth that the depth image holds where no surface drew. A view of two eyes holds the numbers and the plane of each eye in arrays, which the names of one view read for the eye of the pixel.
layout(binding=0) uniform haylen_screenshadows3d_params {
#ifdef HAYLEN_STEREO
    vec4 eye_size[2];
    vec4 eye_projection[2];
    vec4 eye_offsets[2];
    vec4 eye_depth[2];
    vec4 eye_plane[2];
#else
    vec4 view_size;
    vec4 view_projection;
    vec4 view_offsets;
    vec4 view_depth;
    vec4 plane;
#endif
    vec4 settings;
};

#ifdef HAYLEN_STEREO
#define view_size eye_size[haylen_eye]
#define view_projection eye_projection[haylen_eye]
#define view_offsets eye_offsets[haylen_eye]
#define view_depth eye_depth[haylen_eye]
#define plane eye_plane[haylen_eye]
#endif

@sample_type depth_image depth
@sampler_type depth_sampler nonfiltering
layout(binding=0) uniform haylen_layer_texture depth_image;
layout(binding=0) uniform sampler depth_sampler;

out vec4 frag_color;

@include_block haylen_view3d

// How far a point may lie off the plane and still take its shadow, in meters and as a share of its distance from the camera, which the precision of the depth image needs.
const float kPlaneTolerance = 0.005;
const float kPlaneToleranceShare = 0.002;

void main() {
    if (settings.y > 0.5) {
        float depth = texelFetch(haylen_layer_sampler(depth_image, depth_sampler), haylen_layer_texel(ivec2(gl_FragCoord.xy)), 0).r;
        if (depth == settings.z) {
            discard;
        }

        vec3 p = haylen_view_position(gl_FragCoord.xy, depth, view_size, view_projection, view_offsets, view_depth);
        if (abs(dot(plane.xyz, p) + plane.w) > kPlaneTolerance - kPlaneToleranceShare * p.z) {
            discard;
        }
    }
    frag_color = vec4(settings.x);
}
@end

@vs screenshadows3d_volume_vs
@requires multiview feature=stereo
// The matrix from the world to clip space of the view, the world matrix of the instance, the light, its position with 1 or the direction its light travels with 0, the row that gives the depth of a point along the camera, for logarithmic depth the two numbers that turn that depth into the depth of clip space, and the settings: how far the volume reaches from the light in meters, 1 for reversed depth and the distance of the far plane. A view of two eyes holds the matrix and the row of each eye in arrays, which the pass of two views reads for the eye of its view.
layout(binding=1) uniform haylen_screenshadows3d_volume_params {
#ifdef HAYLEN_STEREO
    mat4 volume_eye_view_projection[2];
#else
    mat4 volume_view_projection;
#endif
    mat4 volume_model;
    vec4 volume_light;
#ifdef HAYLEN_STEREO
    vec4 volume_eye_depth_row[2];
#else
    vec4 volume_depth_row;
#endif
    vec4 volume_clip_depth;
    vec4 volume_settings;
};

#ifdef HAYLEN_STEREO
#define volume_view_projection volume_eye_view_projection[gl_ViewIndex]
#define volume_depth_row volume_eye_depth_row[gl_ViewIndex]
#endif

in vec3 volume_position;
in vec3 volume_normal;

#ifdef HAYLEN_LOG_DEPTH
out float volume_distance;
#endif

void main() {
    vec4 world = volume_model * vec4(volume_position, 1.0);
    // The normal of the face turns with the cofactors of the world matrix, which keep it across the faces under any scale, and the sign of its determinant keeps it outward for a mirrored instance.
    mat3 turn = mat3(volume_model);
    vec3 normal = (cross(turn[1], turn[2]) * volume_normal.x + cross(turn[2], turn[0]) * volume_normal.y + cross(turn[0], turn[1]) * volume_normal.z) * sign(determinant(turn));
    vec3 away = volume_light.w > 0.5 ? world.xyz - volume_light.xyz : volume_light.xyz;
    if (dot(normal, away) > 0.0) {
        world.xyz += normalize(away) * volume_settings.x;
    }

    gl_Position = volume_view_projection * world;
    // The far plane would cut off the end of a volume that reaches past it and lose its count, so a vertex past the far plane moves onto it, as a clamp of depth does.
    float view_depth = dot(volume_depth_row, world);
#ifdef HAYLEN_LOG_DEPTH
    view_depth = min(view_depth, volume_settings.z);
    gl_Position.z = view_depth * volume_clip_depth.x + volume_clip_depth.y;
    volume_distance = view_depth;
#else
    if (gl_Position.w > 0.0) {
        gl_Position.z = volume_settings.y > 0.5 ? max(gl_Position.z, 0.0) : min(gl_Position.z, gl_Position.w);
    }
#endif
}
@end

@fs screenshadows3d_volume_fs
#ifdef HAYLEN_LOG_DEPTH
// The numbers of the logarithmic depth of the view, which `haylen_log_depth` of `haylen/3d/view3d.glsl` reads.
layout(binding=0) uniform screenshadows3d_volume_depth {
    vec4 volume_log_depth;
};

in float volume_distance;

@include_block haylen_view3d
#endif

void main() {
#ifdef HAYLEN_LOG_DEPTH
    gl_FragDepth = haylen_log_depth(volume_distance, volume_log_depth);
#endif
}
@end

@program screenshadows3d_depth stereo3d_vs screenshadows3d_depth_fs
@program screenshadows3d stereo3d_vs screenshadows3d_fs
@program screenshadows3d_volume screenshadows3d_volume_vs screenshadows3d_volume_fs
@variants screenshadows3d_depth [stereo]
@variants screenshadows3d [stereo]
@variants screenshadows3d_volume [logdepth] [stereo]
